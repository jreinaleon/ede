// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Removable devices applet for ede-panel. It only shows what udisks2 has: its icon is in the
 * panel while there is a removable volume, and its menu opens or ejects it. Every action is
 * done by the program ede-removable-media, so a slow drive never stops the panel.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "Applet.h"
#include "AppletHover.h"
#include "Udisks.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_draw.H>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <edelib/Db.h>
#include <edelib/Debug.h>
#include <edelib/IconLoader.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>
#include <edelib/SdbusFltk.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(shell_quote)

#define SETTLE_SECONDS 0.3
#define QUERY_TIMEOUT  std::chrono::seconds(10)

/* in a menu label '&' marks a shortcut and '@' starts a symbol */
static std::string menu_text(const std::string &s) {
	std::string ret;
	for(char c : s) {
		if(c == '&' || c == '@') ret += c;
		ret += c;
	}
	return ret;
}

static std::string size_text(std::uint64_t bytes) {
	const char *units[] = {"B", "kB", "MB", "GB", "TB"};
	double v = (double)bytes;
	int u = 0;
	while(v >= 1000 && u < 4) {
		v /= 1000;
		u++;
	}

	char buf[32];
	snprintf(buf, sizeof(buf), v < 10 && u > 0 ? "%.1f %s" : "%.0f %s", v, units[u]);
	return buf;
}

class RemovableMedia : public Fl_Box {
public:
	RemovableMedia() : Fl_Box(0, 0, 30, 25) {
		box(FL_FLAT_BOX);
		/* hidden until there is something to show; without udisks2 it takes no room */
		hide();

		try {
			con_ = sdbus::createSystemBusConnection();
			proxy_ = sdbus::createProxy(*con_, sdbus::ServiceName{udisks::SERVICE}, sdbus::ObjectPath{udisks::ROOT});
			match_ = con_->addMatch(udisks::MATCH, [this](sdbus::Message) { schedule(); }, sdbus::return_slot);
			owner_ = con_->addMatch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
									"arg0='org.freedesktop.UDisks2'",
									[this](sdbus::Message) { schedule(); }, sdbus::return_slot);
			loop_ = std::make_unique<edelib::SdbusFltk>(*con_);
			query();
		} catch(const sdbus::Error &e) {
			E_DEBUG(E_STRLOC ": udisks2 not available: %s\n", e.getMessage().c_str());
		}
	}

	~RemovableMedia() override {
		Fl::remove_timeout(query_cb, this);
	}

	int handle(int e) override {
		if(applet_hover_handle(this, e))
			return 1;

		switch(e) {
			case FL_PUSH:
				return 1;
			case FL_RELEASE:
				show_menu();
				return 1;
			/* reachable with Tab: Enter or Space open the menu */
			case FL_FOCUS:
			case FL_UNFOCUS:
				if(!Fl::visible_focus()) break;
				redraw();
				return 1;
			case FL_KEYBOARD:
				if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
					show_menu();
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
	std::unique_ptr<sdbus::IProxy>      proxy_;
	sdbus::Slot match_, owner_;
	std::unique_ptr<edelib::SdbusFltk>  loop_;
	std::vector<udisks::Volume>         volumes_;
	bool pending_ = false;
	bool has_icon_ = false;

	void schedule() {
		if(pending_) return;
		pending_ = true;
		Fl::add_timeout(SETTLE_SECONDS, query_cb, this);
	}

	static void query_cb(void *o) { static_cast<RemovableMedia *>(o)->query(); }

	void query() {
		pending_ = false;
		try {
			proxy_->callMethodAsync("GetManagedObjects").onInterface("org.freedesktop.DBus.ObjectManager")
				.withTimeout(QUERY_TIMEOUT)
				.uponReplyInvoke([this](std::optional<sdbus::Error> error, const udisks::Objects &objects) {
					show_volumes(error ? std::vector<udisks::Volume>() : udisks::volumes(objects));
				});
		} catch(const sdbus::Error &e) {
			E_DEBUG(E_STRLOC ": %s\n", e.getMessage().c_str());
			show_volumes({});
		}
		loop_->process();
	}

	void show_volumes(std::vector<udisks::Volume> volumes) {
		volumes_ = std::move(volumes);

		bool show_it = !volumes_.empty();
		if(show_it && !has_icon_ && IconLoader::inited()) {
			has_icon_ = IconLoader::set(this, "drive-removable-media", ICON_SIZE_SMALL);
			if(!has_icon_)
				label("USB");
		}

		tooltip(_("Removable devices"));

		if(show_it != (visible() != 0)) {
			if(show_it) show(); else hide();
			EDE_PANEL_APPLET_RELAYOUT(this);
		}
		redraw();
	}

	void show_menu() {
		if(volumes_.empty()) return;

		/* the list may change while the menu is open: work on a copy */
		const std::vector<udisks::Volume> shown = volumes_;

		struct Action {
			const char *option;
			const std::string *path;
		};

		std::vector<std::string>  titles;
		std::vector<Action>       actions;
		std::vector<Fl_Menu_Item> items;
		titles.reserve(shown.size());
		actions.reserve(shown.size() * 3);

		auto add = [&](const char *text, const char *option, const udisks::Volume &v) {
			actions.push_back(Action{option, &v.path});
			items.push_back(Fl_Menu_Item{text, 0, 0, &actions.back(), 0, FL_NORMAL_LABEL, 0, FL_NORMAL_SIZE, 0});
		};

		for(const udisks::Volume &v : shown) {
			titles.push_back(menu_text(v.name + " (" + size_text(v.size) + ")"));
			items.push_back(Fl_Menu_Item{titles.back().c_str(), 0, 0, 0, FL_SUBMENU, FL_NORMAL_LABEL, 0, FL_NORMAL_SIZE, 0});
			if(v.locked) {
				add(_("Unlock..."), "--unlock", v);
			} else {
				add(_("Open"), "--open", v);
				if(!v.mountpoint.empty())
					add(_("Unmount"), "--unmount", v);
			}
			add(_("Eject"), "--eject", v);
			items.push_back(Fl_Menu_Item{});
		}
		items.push_back(Fl_Menu_Item{});

		/*
		 * A client is not told where its windows are, so FLTK can not turn the menu upwards
		 * by itself; and if the compositor moves it, the pointer is read in the wrong place.
		 * The applet asks for the place that fits: above a bottom panel, below a top one.
		 */
		fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
		int menu_h = (int)shown.size() * (fl_height() + Fl::menu_linespacing()) + 2 * Fl::box_dy(FL_UP_BOX) + 2;

		edelib::Db db;
		bool top = db.open_default() && db.get_long("panel.position", 1) == 0;

		const Fl_Menu_Item *picked = items.data()->popup(x(), top ? y() + h() : y() - menu_h);
		if(!picked || !picked->user_data()) return;

		const Action *a = static_cast<const Action *>(picked->user_data());
		run_async("ede-removable-media %s %s", a->option, shell_quote(a->path->c_str()).c_str());
	}
};

EDE_PANEL_APPLET_EXPORT (
 RemovableMedia,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Removable devices",
 "0.1",
 "empty",
 "Jose Reina Leon"
)
