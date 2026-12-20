/*
 *
 * Foreign callbacks
 * Copyright (c) 2005-2009 edelib authors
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

#include <string.h>
#include <edelib/ForeignCallback.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <FL/Fl.H>
#include <FL/Fl_Window.H>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <fstream>
#include <string>

namespace edelib {

/* FNV-1a: the value is sent to other processes, so it must not depend on the standard library */
static unsigned int fcb_hash(const char* str) {
	unsigned int h = 2166136261u;
	for(; *str; str++) { h ^= (unsigned char)*str; h *= 16777619u; }
	return h;
}


typedef void (*ForeignCallback)(Fl_Window*, void*);

struct ForeignCallbackInfo {
	unsigned int    hash_id;
	ForeignCallback cb;
	void            *data;
	Fl_Window       *win;
};

typedef std::list<ForeignCallbackInfo> CallbackList;
typedef std::list<ForeignCallbackInfo>::iterator CallbackListIt;

static CallbackList callback_list;

/*
 * Each process that registers a callback binds an abstract datagram socket named
 * "edelib-fcb-<uid>-<pid>"; foreign_callback_call() finds them in /proc/net/unix and
 * sends the 32-bit id hash to each one. Neither a display server nor D-Bus is needed.
 */
#define FCB_PREFIX "edelib-fcb-"

static int fcb_socket = -1;

static void fcb_read_cb(int fd, void*) {
	uint32_t id;
	while(recv(fd, &id, sizeof(id), 0) == (ssize_t)sizeof(id)) {
		/* the callback may remove itself from the list */
		CallbackList copy = callback_list;
		for(ForeignCallbackInfo &info : copy)
			if(info.hash_id == id && info.cb)
				info.cb(info.win, info.data);
	}
}

static std::string fcb_name_prefix(void) {
	char buf[64];
	snprintf(buf, sizeof(buf), FCB_PREFIX "%u-", (unsigned)getuid());
	return buf;
}

static socklen_t fcb_address(const std::string &name, struct sockaddr_un &addr) {
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	/* abstract namespace: leading NUL, no file in the filesystem */
	size_t n = name.size() < sizeof(addr.sun_path) - 1 ? name.size() : sizeof(addr.sun_path) - 1;
	memcpy(addr.sun_path + 1, name.data(), n);
	return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + n);
}

static bool fcb_listen_once(void) {
	if(fcb_socket >= 0) return true;

	int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if(fd < 0) return false;

	char pid[32];
	snprintf(pid, sizeof(pid), "%u", (unsigned)getpid());

	struct sockaddr_un addr;
	socklen_t len = fcb_address(fcb_name_prefix() + pid, addr);
	if(bind(fd, (struct sockaddr*)&addr, len) != 0) {
		close(fd);
		return false;
	}

	fcb_socket = fd;
	Fl::add_fd(fd, FL_READ, fcb_read_cb);
	return true;
}

static void fcb_send_all(unsigned int id_hash) {
	std::ifstream in("/proc/net/unix");
	if(!in) return;

	int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if(fd < 0) return;

	/* only sockets of this user: the uid is part of the name */
	std::string want = "@" + fcb_name_prefix();
	uint32_t id = id_hash;
	std::string line;

	while(std::getline(in, line)) {
		size_t at = line.rfind(' ');
		if(at == std::string::npos) continue;

		std::string path = line.substr(at + 1);
		if(path.compare(0, want.size(), want) != 0) continue;

		struct sockaddr_un addr;
		socklen_t len = fcb_address(path.substr(1), addr);
		sendto(fd, &id, sizeof(id), MSG_DONTWAIT, (struct sockaddr*)&addr, len);
	}
	close(fd);
}

void foreign_callback_add(Fl_Window *win, const char *id, ForeignCallback cb, void *data) {
	if(!fcb_listen_once()) return;

	/* remove it if exists */
	foreign_callback_remove(cb);

	ForeignCallbackInfo fc;
	fc.hash_id = fcb_hash(id);
	fc.cb = cb;
	fc.data = data;
	fc.win = win;
	callback_list.push_back(fc);
}

void foreign_callback_remove(ForeignCallback cb) {
	if(callback_list.empty())
		return;

	/* FIXME: lock this somehow */
	CallbackListIt it = callback_list.begin(), it_end = callback_list.end();
	while(it != it_end) {
		if((*it).cb == cb)
			it = callback_list.erase(it);
		else
			++it;
	}
}

void foreign_callback_call(const char *id) {
	fcb_send_all(fcb_hash(id));
}

}
