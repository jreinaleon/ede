/*
 * D-BUS stuff
 * Copyright (c) 2008-2026 edelib authors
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

/*
 * EdbusConnection on top of sd-bus (libsystemd). Each object has its own (private) connection.
 * Incoming messages go through one filter that hands signals and method calls to the
 * registered callbacks. With setup_listener_with_fltk() the connection socket is watched by
 * FLTK and messages are processed from its event loop.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <list>
#include <string>

#include <FL/Fl.H>
#include <systemd/sd-bus.h>

#include <edelib/Debug.h>
#include <edelib/EdbusConnection.h>
#include <edelib/EdbusObjectPath.h>

namespace edelib {

struct EdbusConnImpl {
	sd_bus       *bus;
	sd_bus_slot  *filter;
	EdbusError   *err;

	EdbusCallback signal_cb;
	void         *signal_cb_data;

	EdbusCallback method_call_cb;
	void         *method_call_cb_data;

	std::list<std::string> objects;

	int fltk_fd;   /* socket watched by FLTK, or -1 */

	/* so we know if add_signal_match()/add_method_match() were called */
	unsigned int signal_matches, method_matches;

	EdbusConnImpl() : bus(NULL), filter(NULL), err(NULL), signal_cb(NULL), signal_cb_data(NULL),
		method_call_cb(NULL), method_call_cb_data(NULL), fltk_fd(-1), signal_matches(0), method_matches(0) { }

	/* a failed connect() leaves an error but no bus, so disconnect() does not free it */
	~EdbusConnImpl() { delete err; }
};

static void set_error(EdbusConnImpl *dc, const sd_bus_error *e) {
	delete dc->err;
	dc->err = new EdbusError(e->name, e->message);
}

/* lets the message filter (a plain function) use EdbusMessage's private conversion */
struct EdbusMessageAccess {
	static void from_sd_message(EdbusMessage &msg, sd_bus_message *m) { msg.from_sd_message(m); }
};

/* an error from an errno value (sd-bus functions return -errno) */
static void set_errno_error(EdbusConnImpl *dc, int r) {
	sd_bus_error e = SD_BUS_ERROR_NULL;
	sd_bus_error_set_errno(&e, r);
	set_error(dc, &e);
	sd_bus_error_free(&e);
}

static bool have_registered_object(EdbusConnImpl *dc, const char *path) {
	/* without registered objects everything is accepted */
	if(dc->objects.empty())
		return true;
	if(!path)
		return false;

	for(const std::string &o : dc->objects)
		if(o == path) return true;
	return false;
}

static int edbus_filter(sd_bus_message *m, void *data, sd_bus_error *) {
	EdbusConnImpl *dc = (EdbusConnImpl*)data;
	E_ASSERT(dc != NULL);

	uint8_t type = 0;
	sd_bus_message_get_type(m, &type);

	EdbusCallback cb = NULL;
	void *cb_data = NULL;

	if(type == SD_BUS_MESSAGE_SIGNAL) {
		cb = dc->signal_cb;
		cb_data = dc->signal_cb_data;
	} else if(type == SD_BUS_MESSAGE_METHOD_CALL) {
		cb = dc->method_call_cb;
		cb_data = dc->method_call_cb_data;
	}

	if(!cb || !have_registered_object(dc, sd_bus_message_get_path(m)))
		return 0;

	EdbusMessage msg;
	EdbusMessageAccess::from_sd_message(msg, m);

	/* >0: handled; otherwise sd-bus answers unhandled method calls with an error */
	return (cb(&msg, cb_data) > 0) ? 1 : 0;
}

/* processes everything that is queued; also used as FLTK timeout */
static void process_cb(void *d) {
	EdbusConnImpl *dc = (EdbusConnImpl*)d;
	if(!dc->bus) return;

	int r;
	while((r = sd_bus_process(dc->bus, NULL)) > 0)
		;

	if(r < 0 && dc->fltk_fd >= 0) {
		E_WARNING(E_STRLOC ": D-Bus connection lost: %s\n", strerror(-r));
		Fl::remove_fd(dc->fltk_fd);
		dc->fltk_fd = -1;
	}
}

static void fd_cb(int, void *d) {
	process_cb(d);
}

/*
 * Messages can be left in the read queue by a blocking call (sd_bus_call() reads everything
 * that arrives meanwhile): process them from the event loop.
 */
static void schedule_processing(EdbusConnImpl *dc) {
	if(dc->fltk_fd < 0) return;

	Fl::remove_timeout(process_cb, dc);
	Fl::add_timeout(0.0, process_cb, dc);
}

/* AddMatch on the bus daemon */
static bool add_match(EdbusConnImpl *dc, const char *rule) {
	sd_bus_error e = SD_BUS_ERROR_NULL;
	int r = sd_bus_call_method(dc->bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
	                           "AddMatch", &e, NULL, "s", rule);
	if(r < 0) {
		E_WARNING(E_STRLOC ": Adding match '%s' failed: %s\n", rule, e.message ? e.message : strerror(-r));
		set_error(dc, &e);
	}

	sd_bus_error_free(&e);
	schedule_processing(dc);
	return r >= 0;
}

EdbusConnection::EdbusConnection() : dc(NULL) {
}

EdbusConnection::~EdbusConnection() {
	disconnect();
	delete dc;
}

void EdbusConnection::setup_filter(void) {
	E_ASSERT(dc != NULL);
	E_ASSERT(dc->bus != NULL);

	/* without explicit matches, listen to every signal */
	if(dc->signal_matches == 0 && !add_match(dc, "type='signal'"))
		return;

	if(dc->method_matches == 0) {
		const char *name = unique_name();
		if(name) {
			std::string rule = std::string("destination='") + name + "'";
			if(!add_match(dc, rule.c_str()))
				return;
		} else {
			E_WARNING(E_STRLOC ": Unable to get unique name\n");
		}
	}

	if(!dc->filter) {
		int r = sd_bus_add_filter(dc->bus, &dc->filter, edbus_filter, dc);
		if(r < 0)
			E_WARNING(E_STRLOC ": Unable to install the message filter: %s\n", strerror(-r));
	}
}

bool EdbusConnection::connect(EdbusConnectionType ctype) {
	if(!dc)
		dc = new EdbusConnImpl;
	else if(dc->bus)
		disconnect();

	/* a new, private connection each time (sd_bus_open_*, not the shared sd_bus_default_*) */
	int r = (ctype == EDBUS_SYSTEM) ? sd_bus_open_system(&dc->bus) : sd_bus_open_user(&dc->bus);

	if(r < 0) {
		E_WARNING(E_STRLOC ": Connection error: %s\n", strerror(-r));
		set_errno_error(dc, r);
		dc->bus = NULL;
		return false;
	}

	return true;
}

void EdbusConnection::disconnect(void) {
	/* nothing to do if never connected or already disconnected (the destructor calls it too) */
	if(!dc || !dc->bus)
		return;

	if(dc->fltk_fd >= 0) {
		Fl::remove_fd(dc->fltk_fd);
		dc->fltk_fd = -1;
	}
	Fl::remove_timeout(process_cb, dc);

	dc->filter = sd_bus_slot_unref(dc->filter);
	dc->bus = sd_bus_flush_close_unref(dc->bus);

	delete dc->err;
	dc->err = NULL;

	dc->signal_cb = NULL;
	dc->signal_cb_data = NULL;
	dc->method_call_cb = NULL;
	dc->method_call_cb_data = NULL;

	dc->objects.clear();
	dc->signal_matches = dc->method_matches = 0;
}

bool EdbusConnection::connected(void) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, false);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, false);

	return sd_bus_is_open(dc->bus) > 0;
}

bool EdbusConnection::send(const EdbusMessage& content) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, false);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, false);

	sd_bus_message *m = NULL;
	int r = content.to_sd_message(dc->bus, &m);
	if(r < 0) {
		E_WARNING(E_STRLOC ": Can't create the message: %s\n", strerror(-r));
		return false;
	}

	/* with a cookie, method calls are sent expecting a reply, as libdbus did */
	uint64_t cookie;
	r = sd_bus_send(dc->bus, m, &cookie);
	sd_bus_message_unref(m);

	if(r < 0) {
		E_WARNING(E_STRLOC ": Message sending failed: %s\n", strerror(-r));
		return false;
	}

	sd_bus_flush(dc->bus);
	return true;
}

bool EdbusConnection::send_with_reply_and_block(const EdbusMessage& content, int timeout_ms, EdbusMessage& ret) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, false);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, false);

	sd_bus_message *m = NULL, *reply = NULL;
	int r = content.to_sd_message(dc->bus, &m);
	if(r < 0) {
		E_WARNING(E_STRLOC ": Can't create the message: %s\n", strerror(-r));
		set_errno_error(dc, r);
		return false;
	}

	sd_bus_error e = SD_BUS_ERROR_NULL;
	/* a negative timeout meant "the default" in libdbus; 0 is the sd-bus default */
	uint64_t usec = timeout_ms > 0 ? (uint64_t)timeout_ms * 1000 : 0;

	r = sd_bus_call(dc->bus, m, usec, &e, &reply);
	sd_bus_message_unref(m);
	schedule_processing(dc);

	if(r < 0) {
		if(!sd_bus_error_is_set(&e))
			sd_bus_error_set_errno(&e, r);

		E_WARNING(E_STRLOC ": Sending error: %s, %s\n", e.name, e.message ? e.message : "");
		set_error(dc, &e);
		sd_bus_error_free(&e);
		return false;
	}

	ret.from_sd_message(reply);
	sd_bus_message_unref(reply);
	sd_bus_error_free(&e);
	return true;
}

bool EdbusConnection::request_name(const char* name, int mode) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, false);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, false);
	E_ASSERT(mode >= 0 && "Invalid 'mode' value");

	uint64_t flags = 0;
	if(!(mode & EDBUS_NAME_NO_REPLACE)) {
		if(mode & EDBUS_NAME_ALLOW_REPLACE)
			flags |= SD_BUS_NAME_ALLOW_REPLACEMENT;
		if(mode & EDBUS_NAME_REPLACE_EXISTING)
			flags |= SD_BUS_NAME_REPLACE_EXISTING;
	}

	/* without SD_BUS_NAME_QUEUE it fails unless we become the primary owner */
	int r = sd_bus_request_name(dc->bus, name, flags);
	schedule_processing(dc);

	if(r < 0) {
		E_WARNING(E_STRLOC ": Name request error for %s: %s\n", name, strerror(-r));
		set_errno_error(dc, r);
		return false;
	}

	return true;
}

const char* EdbusConnection::unique_name(void) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, NULL);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, NULL);

	const char *n = NULL;
	if(sd_bus_get_unique_name(dc->bus, &n) < 0)
		return NULL;
	return n;
}

void EdbusConnection::signal_callback(EdbusCallback cb, void* data) {
	E_RETURN_IF_FAIL(dc != NULL);

	dc->signal_cb = cb;
	dc->signal_cb_data = data;
}

void EdbusConnection::method_callback(EdbusCallback cb, void* data) {
	E_RETURN_IF_FAIL(dc != NULL);

	dc->method_call_cb = cb;
	dc->method_call_cb_data = data;
}

void EdbusConnection::add_signal_match(const char* path, const char* interface, const char* name) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	std::string rule = std::string("type='signal',path='") + path + "',interface='" + interface +
	                   "',member='" + name + "'";
	if(add_match(dc, rule.c_str()))
		dc->signal_matches++;
}

void EdbusConnection::add_method_match(const char* path, const char* interface, const char* name) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	const char *u = unique_name();
	if(!u) return;

	std::string rule = std::string("destination='") + u + "',path='" + path + "',interface='" + interface +
	                   "',member='" + name + "'";
	if(add_match(dc, rule.c_str()))
		dc->method_matches++;
}

void EdbusConnection::register_object(const char* path) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	E_ASSERT(path != NULL);
	E_ASSERT(EdbusObjectPath::valid_path(path) && "Got invalid object path");

	for(const std::string &o : dc->objects)
		if(o == path) return;
	dc->objects.push_back(path);
}

void EdbusConnection::unregister_object(const char* path) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	E_ASSERT(path != NULL);
	E_ASSERT(EdbusObjectPath::valid_path(path) && "Got invalid object path");

	dc->objects.remove(path);
}

void EdbusConnection::setup_listener_with_fltk(void) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	setup_filter();

	if(dc->fltk_fd < 0) {
		dc->fltk_fd = sd_bus_get_fd(dc->bus);
		if(dc->fltk_fd < 0) {
			E_WARNING(E_STRLOC ": Unable to get the connection socket\n");
			return;
		}
		Fl::add_fd(dc->fltk_fd, FL_READ, fd_cb, dc);
	}

	/* whatever arrived before */
	schedule_processing(dc);
}

void EdbusConnection::setup_listener(void) {
	E_RETURN_IF_FAIL(dc != NULL);
	E_RETURN_IF_FAIL(dc->bus != NULL);

	setup_filter();
}

int EdbusConnection::wait(int timeout_ms) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, 0);
	E_RETURN_VAL_IF_FAIL(dc->bus != NULL, 0);

	/* like dbus_connection_read_write_dispatch(): dispatch, or wait and dispatch; false once disconnected */
	int r = sd_bus_process(dc->bus, NULL);
	if(r < 0) return 0;
	if(r > 0) return 1;

	r = sd_bus_wait(dc->bus, timeout_ms < 0 ? (uint64_t)-1 : (uint64_t)timeout_ms * 1000);
	if(r < 0) return 0;

	return sd_bus_process(dc->bus, NULL) >= 0;
}

EdbusError* EdbusConnection::error(void) {
	E_RETURN_VAL_IF_FAIL(dc != NULL, NULL);
	return dc->err;
}

}
