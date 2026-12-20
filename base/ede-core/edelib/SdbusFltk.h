// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Drives a sdbus-c++ connection from the FLTK event loop, without a thread of its own.
 *
 * sdbus-c++ asks the caller to poll one fd (plus an event fd that other threads use to wake
 * the loop) for the events it names, to wait at most until its timeout, and to call
 * processPendingEvent() after each wake-up. The poll data can change after every call, so it
 * is read again each time and the FLTK watches are adjusted to it.
 *
 *   auto conn = sdbus::createSessionBusConnection();
 *   edelib::SdbusFltk loop(*conn);
 *   // ... create proxies and objects on *conn, then run the FLTK loop as usual
 *
 * Header only: it needs sdbus-c++ and FLTK, nothing else.
 */

#ifndef __EDELIB_SDBUSFLTK_H__
#define __EDELIB_SDBUSFLTK_H__

#include <poll.h>

#include <sdbus-c++/sdbus-c++.h>

#include <FL/Fl.H>

namespace edelib {

class SdbusFltk {
public:
	explicit SdbusFltk(sdbus::IConnection &conn) : conn_(conn) {
		refresh();
	}

	~SdbusFltk() {
		unwatch();
		Fl::remove_timeout(timeout_cb, this);
	}

	SdbusFltk(const SdbusFltk &) = delete;
	SdbusFltk &operator=(const SdbusFltk &) = delete;

	/* handles whatever is queued and re-arms the watches; call it after a blocking call too */
	void process(void) {
		try {
			while(conn_.processPendingEvent())
				;
		} catch(const sdbus::Error &) {
			/* a failing handler must not take the event loop down */
		}
		refresh();
	}

private:
	sdbus::IConnection &conn_;
	int fd_ = -1;
	short events_ = 0;
	int event_fd_ = -1;

	static int to_fl(short events) {
		int r = 0;
		if(events & POLLIN)  r |= FL_READ;
		if(events & POLLOUT) r |= FL_WRITE;
		return r;
	}

	static void fd_cb(int, void *d) {
		static_cast<SdbusFltk *>(d)->process();
	}

	static void timeout_cb(void *d) {
		static_cast<SdbusFltk *>(d)->process();
	}

	void unwatch(void) {
		if(fd_ >= 0) Fl::remove_fd(fd_);
		if(event_fd_ >= 0 && event_fd_ != fd_) Fl::remove_fd(event_fd_);
		fd_ = event_fd_ = -1;
	}

	void refresh(void) {
		const sdbus::IConnection::PollData pd = conn_.getEventLoopPollData();

		if(pd.fd != fd_ || pd.events != events_ || pd.eventFd != event_fd_) {
			unwatch();
			fd_ = pd.fd;
			events_ = pd.events;
			event_fd_ = pd.eventFd;
			Fl::add_fd(fd_, to_fl(events_), fd_cb, this);
			if(event_fd_ >= 0 && event_fd_ != fd_)
				Fl::add_fd(event_fd_, FL_READ, fd_cb, this);
		}

		/* the timeout is a maximum: waking earlier is harmless */
		Fl::remove_timeout(timeout_cb, this);
		int ms = pd.getPollTimeout();
		if(ms >= 0)
			Fl::add_timeout(ms / 1000.0, timeout_cb, this);
	}
};

}

#endif
