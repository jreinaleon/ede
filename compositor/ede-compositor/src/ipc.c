// SPDX-License-Identifier: GPL-2.0-or-later
// See ipc.h. Whatever a client sends is untrusted: lines are cut and parsed by ipc_parse.c,
// commands go through config.c, which checks every value again.

#include "ipc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <wlr/util/log.h>

#include "config.h"
#include "ipc_parse.h"
#include "server.h"

// Safeguard: more clients than the applier and a settings dialog ever need.
static constexpr int MAX_CLIENTS = 8;

struct ipc_client {
	struct wl_list link;
	struct server *server;
	int fd;
	struct wl_event_source *source;
	struct ipc_framer framer;
	bool dead; // a reply failed: close once the current read is processed
};

struct ipc {
	struct server *server;
	int listen_fd;
	struct wl_event_source *listen_source;
	char path[sizeof(((struct sockaddr_un *)nullptr)->sun_path)];
	struct wl_list clients; // struct ipc_client.link
	int n_clients;
};

static void client_destroy(struct ipc_client *client)
{
	wl_event_source_remove(client->source);
	close(client->fd);
	wl_list_remove(&client->link);
	client->server->ipc->n_clients--;
	free(client);
}

static void reply(struct ipc_client *client, const char *status, const char *reason)
{
	char text[160];
	int length = reason != nullptr ? snprintf(text, sizeof(text), "%s %s\n", status, reason)
		: snprintf(text, sizeof(text), "%s\n", status);
	if (length < 0 || (size_t)length >= sizeof(text)) {
		client->dead = true;
		return;
	}
	// A client that does not read its replies is closed, never waited for.
	if (send(client->fd, text, (size_t)length, MSG_NOSIGNAL | MSG_DONTWAIT) != length) {
		client->dead = true;
	}
}

static bool on_line(void *user, const char *line, size_t length)
{
	struct ipc_client *client = user;
	struct server *server = client->server;
	if (line == nullptr) {
		reply(client, "error", "line too long");
		return !client->dead;
	}
	struct ipc_command command;
	const char *reason = ipc_parse_line(line, length, &command);
	if (reason == nullptr) {
		switch (command.type) {
		case IPC_READY:
			startup_ready(server);
			break;
		case IPC_WINDOWS: {
			char list[2048];
			view_list_boxes(server, list, sizeof(list));
			// longer than other replies: a client that does not read it is closed all the same
			char text[2100];
			int size = snprintf(text, sizeof(text), "ok%s%s\n", list[0] != '\0' ? " " : "", list);
			if (size < 0 || (size_t)size >= sizeof(text) ||
			    send(client->fd, text, (size_t)size, MSG_NOSIGNAL | MSG_DONTWAIT) != size) {
				client->dead = true;
			}
			return !client->dead;
		}
		case IPC_OUTPUT_ADD: {
			char name[64];
			reason = output_test_add(server, name, sizeof(name));
			if (reason == nullptr) {
				reply(client, "ok", name); // the name of the new output
				return !client->dead;
			}
			break;
		}
		case IPC_OUTPUT_REMOVE:
			reason = output_test_remove(server, command.name);
			break;
		case IPC_EXIT:
			reply(client, "ok", nullptr);
			wlr_log(WLR_INFO, "exit asked through the IPC");
			wl_display_terminate(server->display);
			return false;
		default:
			reason = config_apply(server, &command);
			break;
		}
	}
	if (reason != nullptr) {
		wlr_log(WLR_DEBUG, "IPC: %s", reason);
		reply(client, "error", reason);
	} else {
		// The parser refused control bytes, so the line is safe to log.
		wlr_log(WLR_DEBUG, "IPC: %.*s", (int)length, line);
		reply(client, "ok", nullptr);
	}
	return !client->dead;
}

static int client_readable(int, uint32_t mask, void *data)
{
	struct ipc_client *client = data;
	if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		client_destroy(client);
		return 0;
	}
	char buffer[512];
	ssize_t count = read(client->fd, buffer, sizeof(buffer));
	if (count < 0) {
		if (errno == EAGAIN || errno == EINTR) {
			return 0;
		}
		client_destroy(client);
		return 0;
	}
	if (count == 0) {
		client_destroy(client);
		return 0;
	}
	ipc_framer_feed(&client->framer, buffer, (size_t)count, on_line, client);
	if (client->dead) {
		client_destroy(client);
	}
	return 0;
}

static int listen_readable(int, uint32_t, void *data)
{
	struct ipc *ipc = data;
	int fd = accept4(ipc->listen_fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
	if (fd < 0) {
		if (errno != EAGAIN && errno != EINTR && errno != ECONNABORTED) {
			wlr_log_errno(WLR_ERROR, "IPC accept");
		}
		return 0;
	}
	struct ucred peer;
	socklen_t size = sizeof(peer);
	if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0 || peer.uid != geteuid()) {
		wlr_log(WLR_ERROR, "IPC: connection from another user refused");
		close(fd);
		return 0;
	}
	if (ipc->n_clients >= MAX_CLIENTS) {
		wlr_log(WLR_ERROR, "IPC: too many clients");
		close(fd);
		return 0;
	}
	struct ipc_client *client = calloc(1, sizeof(*client));
	if (client == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		close(fd);
		return 0;
	}
	client->server = ipc->server;
	client->fd = fd;
	struct wl_event_loop *loop = wl_display_get_event_loop(ipc->server->display);
	client->source = wl_event_loop_add_fd(loop, fd, WL_EVENT_READABLE, client_readable, client);
	if (client->source == nullptr) {
		close(fd);
		free(client);
		return 0;
	}
	wl_list_insert(&ipc->clients, &client->link);
	ipc->n_clients++;
	return 0;
}

// Makes the listening socket at `path` (private to the user). Returns its fd, or -1.
static int listen_on(const char *path)
{
	// A leftover socket of ours (a crash) is replaced; anything else in the way is not touched.
	struct stat st;
	if (lstat(path, &st) == 0) {
		if (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || unlink(path) != 0) {
			wlr_log(WLR_ERROR, "IPC: %s is in the way", path);
			return -1;
		}
	}
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	size_t length = strlen(path);
	if (length >= sizeof(address.sun_path)) {
		wlr_log(WLR_ERROR, "IPC: the socket path is too long");
		return -1;
	}
	memcpy(address.sun_path, path, length + 1);

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0) {
		wlr_log_errno(WLR_ERROR, "IPC socket");
		return -1;
	}
	mode_t old_umask = umask(0177);
	int rc = bind(fd, (struct sockaddr *)&address, sizeof(address));
	umask(old_umask);
	if (rc != 0) {
		wlr_log_errno(WLR_ERROR, "IPC bind %s", path);
		close(fd);
		return -1;
	}
	if (chmod(path, 0600) != 0 || listen(fd, 4) != 0) {
		wlr_log_errno(WLR_ERROR, "IPC listen");
		unlink(path);
		close(fd);
		return -1;
	}
	return fd;
}

bool ipc_init(struct server *server, const char *display)
{
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	if (runtime == nullptr || runtime[0] != '/') {
		wlr_log(WLR_ERROR, "IPC: XDG_RUNTIME_DIR is not set");
		return false;
	}
	struct ipc *ipc = calloc(1, sizeof(*ipc));
	if (ipc == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return false;
	}
	int length = snprintf(ipc->path, sizeof(ipc->path), "%s/ede-compositor-%s.sock", runtime, display);
	if (length < 0 || (size_t)length >= sizeof(ipc->path)) {
		wlr_log(WLR_ERROR, "IPC: the socket path is too long");
		free(ipc);
		return false;
	}
	int fd = listen_on(ipc->path);
	if (fd < 0) {
		free(ipc);
		return false;
	}
	struct wl_event_loop *loop = wl_display_get_event_loop(server->display);
	struct wl_event_source *source = wl_event_loop_add_fd(loop, fd, WL_EVENT_READABLE,
		listen_readable, ipc);
	if (source == nullptr) {
		unlink(ipc->path);
		close(fd);
		free(ipc);
		return false;
	}
	ipc->server = server;
	ipc->listen_fd = fd;
	ipc->listen_source = source;
	wl_list_init(&ipc->clients);
	server->ipc = ipc;
	wlr_log(WLR_INFO, "IPC on %s", ipc->path);
	return true;
}

void ipc_finish(struct server *server)
{
	struct ipc *ipc = server->ipc;
	if (ipc == nullptr) {
		return;
	}
	struct ipc_client *client;
	struct ipc_client *tmp;
	wl_list_for_each_safe(client, tmp, &ipc->clients, link) {
		client_destroy(client);
	}
	wl_event_source_remove(ipc->listen_source);
	close(ipc->listen_fd);
	unlink(ipc->path);
	free(ipc);
	server->ipc = nullptr;
}
