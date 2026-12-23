// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Software updates applet for ede-panel: its icon is in the panel while PackageKit knows of
 * updates, and a click opens ede-updates. It only reads; refreshing the package lists and
 * installing are done by the program.
 */

#include <edelib/Nls.h>
#include <config.h>

#include "Applet.h"
#include "AppletHover.h"
#include "PackageKit.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

#include <edelib/Debug.h>
#include <edelib/IconLoader.h>
#include <edelib/Run.h>
#include <edelib/SdbusFltk.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(run_async)

/* the login is busy enough: the first look comes a little later */
#define FIRST_SECONDS  30.0
/* changes come in bursts */
#define SETTLE_SECONDS 5.0

class Updates : public Fl_Box {
public:
	Updates() : Fl_Box(0, 0, 30, 25) {
		box(FL_FLAT_BOX);
		/* hidden until there is something to say; without PackageKit it takes no room */
		hide();

		try {
			con_ = sdbus::createSystemBusConnection();
			client_ = std::make_unique<pk::Client>(*con_, "", true);
			client_->on_updates_changed([this] { schedule(SETTLE_SECONDS); });
			loop_ = std::make_unique<edelib::SdbusFltk>(*con_);
			schedule(FIRST_SECONDS);
		} catch(const sdbus::Error &e) {
			E_DEBUG(E_STRLOC ": no system bus: %s\n", e.getMessage().c_str());
		}
	}

	~Updates() override {
		Fl::remove_timeout(query_cb, this);
	}

	int handle(int e) override {
		if(applet_hover_handle(this, e))
			return 1;

		switch(e) {
			case FL_PUSH:
				return 1;
			case FL_RELEASE:
				open();
				return 1;
			/* reachable with Tab: Enter or Space open the program */
			case FL_FOCUS:
			case FL_UNFOCUS:
				if(!Fl::visible_focus()) break;
				redraw();
				return 1;
			case FL_KEYBOARD:
				if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
					open();
					return 1;
				}
				break;
		}

		return Fl_Box::handle(e);
	}

	void draw() override {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}

private:
	std::unique_ptr<sdbus::IConnection> con_;
	std::unique_ptr<pk::Client>         client_;
	std::unique_ptr<edelib::SdbusFltk>  loop_;
	std::string tip_;
	bool has_icon_ = false;

	static void open() { run_async("ede-updates"); }

	void schedule(double seconds) {
		Fl::remove_timeout(query_cb, this);
		Fl::add_timeout(seconds, query_cb, this);
	}

	static void query_cb(void *o) { static_cast<Updates *>(o)->query(); }

	void query() {
		const bool asked = client_->updates([this](const pk::Result &r) {
			const auto count = std::count_if(r.packages.begin(), r.packages.end(),
			                                 [](const pk::Package &p) { return p.info != pk::BLOCKED; });
			show_count(r ? static_cast<int>(count) : 0);
		});
		if(!asked)
			schedule(SETTLE_SECONDS);
		loop_->process();
	}

	void show_count(int count) {
		const bool show_it = count > 0;
		if(show_it) {
			if(!has_icon_ && IconLoader::inited()) {
				has_icon_ = IconLoader::set(this, "system-software-update", ICON_SIZE_SMALL);
				if(!has_icon_)
					label("UP");
			}
			char buf[128];
			snprintf(buf, sizeof(buf), _("Updates available: %d"), count);
			tip_ = buf;
			tooltip(tip_.c_str());
		}

		if(show_it != (visible() != 0)) {
			if(show_it) show(); else hide();
			EDE_PANEL_APPLET_RELAYOUT(this);
		}
		redraw();
	}
};

EDE_PANEL_APPLET_EXPORT (
 Updates,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Software updates",
 "0.1",
 "empty",
 "Jose Reina Leon"
)
