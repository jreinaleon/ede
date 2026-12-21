/*
 * One instance of a program per user session
 * Copyright (c) 2026 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/Debug.h>

#include <FL/Fl.H>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <wayland-client.h>
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

namespace edelib {

/* arguments larger than this are cut: they are a tab name or a few paths */
static const size_t MAX_MESSAGE = 64 * 1024;

static SingleInstanceCallback instance_cb;
static void *instance_cb_data;
static int listen_fd = -1;
/* data received so far from each connected later instance */
static std::map<int, std::string> pending;

/*
 * Abstract socket (first byte NUL): no file to clean up, released by the kernel when the
 * process exits, and private to the network namespace. Named after the user and the program.
 */
static socklen_t make_address(const char *name, sockaddr_un &addr) {
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	int n = snprintf(addr.sun_path + 1, sizeof(addr.sun_path) - 1, "edelib-single-instance/%u/%s",
	                 (unsigned)getuid(), name);
	if(n < 0 || (size_t)n >= sizeof(addr.sun_path) - 1)
		n = (int)sizeof(addr.sun_path) - 2;
	return (socklen_t)(offsetof(sockaddr_un, sun_path) + 1 + n);
}

/* the message is argv[1..], each one ending with NUL */
static void deliver(const std::string &msg) {
	if(!instance_cb) return;

	std::vector<const char*> args;
	for(size_t pos = 0; pos < msg.size(); ) {
		size_t end = msg.find('\0', pos);
		if(end == std::string::npos) break;
		args.push_back(msg.c_str() + pos);
		pos = end + 1;
	}
	instance_cb((int)args.size(), args.data(), instance_cb_data);
}

static void client_cb(int fd, void *) {
	char buf[4096];
	ssize_t n = read(fd, buf, sizeof(buf));
	if(n < 0 && (errno == EAGAIN || errno == EINTR)) return;

	std::string &msg = pending[fd];
	if(n > 0 && msg.size() < MAX_MESSAGE) {
		msg.append(buf, (size_t)n);
		return;
	}

	/* end of the message (or an error): hand it over */
	std::string done = std::move(msg);
	pending.erase(fd);
	Fl::remove_fd(fd);
	close(fd);
	deliver(done);
}

static void listen_cb(int fd, void *) {
	int c = accept4(fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
	if(c < 0) return;
	pending[c].clear();
	Fl::add_fd(c, FL_READ, client_cb);
}

static void send_arguments(int fd, int argc, char **argv) {
	std::string msg;
	for(int i = 1; i < argc && argv && argv[i]; i++) {
		msg += argv[i];
		msg += '\0';
	}

	const char *p = msg.data();
	size_t left = msg.size();
	while(left > 0) {
		ssize_t n = write(fd, p, left);
		if(n < 0) {
			if(errno == EINTR) continue;
			break;
		}
		p += n;
		left -= (size_t)n;
	}
	shutdown(fd, SHUT_WR);
}

/* ---- raise the running instance: wlr-foreign-toplevel-management ---- */

namespace {

struct Toplevel {
	zwlr_foreign_toplevel_handle_v1 *handle = nullptr;
	std::string app_id, title;
	bool minimized = false;
};

struct Raiser {
	wl_seat *seat = nullptr;
	zwlr_foreign_toplevel_manager_v1 *manager = nullptr;
	std::vector<std::unique_ptr<Toplevel>> toplevels;
};

void tl_output_enter(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) { }
void tl_output_leave(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) { }
void tl_done(void*, zwlr_foreign_toplevel_handle_v1*) { }
void tl_closed(void*, zwlr_foreign_toplevel_handle_v1*) { }
void tl_parent(void*, zwlr_foreign_toplevel_handle_v1*, zwlr_foreign_toplevel_handle_v1*) { }

void tl_title(void *d, zwlr_foreign_toplevel_handle_v1*, const char *title) {
	((Toplevel*)d)->title = title ? title : "";
}

void tl_app_id(void *d, zwlr_foreign_toplevel_handle_v1*, const char *id) {
	((Toplevel*)d)->app_id = id ? id : "";
}

void tl_state(void *d, zwlr_foreign_toplevel_handle_v1*, wl_array *state) {
	Toplevel *t = (Toplevel*)d;
	t->minimized = false;
	/* wl_array_for_each assigns from void*, which C++ does not allow */
	const uint32_t *s = (const uint32_t*)state->data;
	for(size_t i = 0; i < state->size / sizeof(uint32_t); i++)
		if(s[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED) t->minimized = true;
}

const zwlr_foreign_toplevel_handle_v1_listener toplevel_listener = {
	tl_title, tl_app_id, tl_output_enter, tl_output_leave, tl_state, tl_done, tl_closed, tl_parent
};

void mgr_toplevel(void *d, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1 *h) {
	auto t = std::make_unique<Toplevel>();
	t->handle = h;
	zwlr_foreign_toplevel_handle_v1_add_listener(h, &toplevel_listener, t.get());
	((Raiser*)d)->toplevels.push_back(std::move(t));
}

void mgr_finished(void*, zwlr_foreign_toplevel_manager_v1*) { }

const zwlr_foreign_toplevel_manager_v1_listener manager_listener = { mgr_toplevel, mgr_finished };

void reg_global(void *d, wl_registry *reg, uint32_t id, const char *iface, uint32_t version) {
	Raiser *r = (Raiser*)d;
	if(!r->seat && strcmp(iface, wl_seat_interface.name) == 0) {
		r->seat = (wl_seat*)wl_registry_bind(reg, id, &wl_seat_interface, 1);
	} else if(!r->manager && strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0) {
		r->manager = (zwlr_foreign_toplevel_manager_v1*)
			wl_registry_bind(reg, id, &zwlr_foreign_toplevel_manager_v1_interface, version < 3 ? version : 3);
	}
}

void reg_remove(void*, wl_registry*, uint32_t) { }

const wl_registry_listener registry_listener = { reg_global, reg_remove };

}

/* own connection, so this works before (and without) any FLTK window */
static void raise_window(const char *app_id, const char *title) {
	wl_display *dpy = wl_display_connect(NULL);
	if(!dpy) return;

	Raiser r;
	wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &registry_listener, &r);
	wl_display_roundtrip(dpy);

	if(r.manager && r.seat) {
		zwlr_foreign_toplevel_manager_v1_add_listener(r.manager, &manager_listener, &r);
		/* the toplevels, then their app_id and state */
		wl_display_roundtrip(dpy);
		wl_display_roundtrip(dpy);

		for(const auto &t : r.toplevels) {
			if(t->app_id != app_id) continue;
			if(title && t->title != title) continue;
			if(t->minimized) zwlr_foreign_toplevel_handle_v1_unset_minimized(t->handle);
			zwlr_foreign_toplevel_handle_v1_activate(t->handle, r.seat);
		}
		wl_display_roundtrip(dpy);
	} else {
		E_WARNING(_("%s: no wlr-foreign-toplevel-management: the running instance is not raised\n"), E_STRLOC);
	}

	/* the compositor drops the objects of a closed connection */
	wl_display_disconnect(dpy);
}

bool single_instance(const char *name, int argc, char **argv) {
	E_RETURN_VAL_IF_FAIL(name != NULL && *name, true);

	/* already the running instance */
	if(listen_fd >= 0) return true;

	sockaddr_un addr;
	socklen_t len = make_address(name, addr);

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if(fd < 0) return true;

	if(bind(fd, (sockaddr*)&addr, len) == 0) {
		if(listen(fd, 8) == 0) {
			listen_fd = fd;
			Fl::add_fd(fd, FL_READ, listen_cb);
			return true;
		}
		close(fd);
		return true;
	}

	int err = errno;
	close(fd);
	if(err != EADDRINUSE) return true;

	/* another instance holds the name: hand it the arguments, then raise its window */
	fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if(fd >= 0) {
		if(connect(fd, (sockaddr*)&addr, len) == 0)
			send_arguments(fd, argc, argv);
		close(fd);
	}

	raise_window(name, NULL);
	return false;
}

void toplevel_raise(const char *app_id, const char *title) {
	E_RETURN_IF_FAIL(app_id != NULL);
	raise_window(app_id, title);
}

void single_instance_callback(SingleInstanceCallback cb, void *data) {
	instance_cb = cb;
	instance_cb_data = data;
}

}
