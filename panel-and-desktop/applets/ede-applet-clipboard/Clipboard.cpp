// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Clipboard history applet for ede-panel.
 *
 * While the applet is in the panel, `wl-paste --watch` hands everything that is copied (text and
 * pictures) to `cliphist`, which keeps it. A click opens a menu with the last entries: picking
 * one puts it back in the clipboard with `wl-copy`. It needs data-control in the compositor;
 * without it, or without those programs, the applet takes no room.
 */

#include "Applet.h"
#include "AppletHover.h"
#include "History.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/fl_draw.H>

#include <cstdio>
#include <string>
#include <vector>

#include <edelib/Db.h>
#include <edelib/IconLoader.h>
#include <edelib/Nls.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)

#define MENU_ENTRIES 15    /* more make a menu taller than a small screen */
#define MENU_CHARS   48
#define CHECK_TIME   1.0   /* a watcher the compositor does not accept ends at once */

class Clipboard : public Fl_Box {
private:
	edclip::Child text_watcher, image_watcher;
	bool menu_open = false, icon_set = false;

	bool watch() {
		bool ok = true;
		if(!text_watcher.running())
			ok = text_watcher.start({"wl-paste", "--type", "text", "--watch", "cliphist", "store"});
		if(!image_watcher.running())
			ok = image_watcher.start({"wl-paste", "--type", "image", "--watch", "cliphist", "store"}) && ok;
		return ok;
	}

	static void check_cb(void *o) { static_cast<Clipboard *>(o)->check(); }
	void check();
	void set_icon();
	void take_no_room();
	void menu();

public:
	Clipboard();
	~Clipboard() override { Fl::remove_timeout(check_cb, this); }
	int handle(int e) override;
	void draw() override {
		set_icon();
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

Clipboard::Clipboard() : Fl_Box(0, 0, 30, 25) {
	box(FL_FLAT_BOX);

	for(const char *program : {"wl-paste", "wl-copy", "cliphist"}) {
		if(edclip::in_path(program)) continue;
		fprintf(stderr, _("ede-applet-clipboard: '%s' is not installed: no clipboard history\n"), program);
		hide();
		return;
	}
	if(!watch()) {
		hide();
		return;
	}

	tooltip(_("Clipboard history"));
	set_icon();
	Fl::add_timeout(CHECK_TIME, check_cb, this);
}

/* the icon theme may not be ready when the applet is made */
void Clipboard::set_icon() {
	if(icon_set || !IconLoader::inited()) return;
	icon_set = true;
	IconLoader::set(this, "edit-paste", ICON_SIZE_SMALL);
}

void Clipboard::take_no_room() {
	hide();
	EDE_PANEL_APPLET_RELAYOUT(this);
	if(parent()) parent()->redraw();
}

void Clipboard::check() {
	if(text_watcher.running() && image_watcher.running()) return;
	fprintf(stderr, "%s", _("ede-applet-clipboard: the clipboard cannot be watched (no data-control): no clipboard history\n"));
	text_watcher.stop();
	image_watcher.stop();
	take_no_room();
}

void Clipboard::menu() {
	if(menu_open) return;
	watch(); /* if a watcher ended since the panel started */

	std::string output;
	const bool read = edclip::run({"cliphist", "list"}, {}, &output);
	const std::vector<edclip::Entry> entries = edclip::parse_list(output, MENU_ENTRIES);

	/* the labels first: the items keep pointers to them */
	std::vector<std::string> labels;
	for(const edclip::Entry &e : entries) {
		if(e.image.empty()) {
			labels.push_back(edclip::escape_label(edclip::shorten(e.preview, MENU_CHARS)));
		} else {
			char buf[128];
			snprintf(buf, sizeof(buf), _("Picture %s (%s)"), e.dimensions.c_str(), e.size.c_str());
			labels.push_back(edclip::escape_label(buf));
		}
	}

	std::vector<Fl_Menu_Item> items;
	auto add = [&items](const char *label, int flags) {
		Fl_Menu_Item item{};
		item.text = label;
		item.flags = flags;
		item.labelsize_ = FL_NORMAL_SIZE;
		items.push_back(item);
	};
	int dividers = 0;
	if(!read)
		add(_("The history cannot be read"), FL_MENU_INACTIVE);
	else if(entries.empty())
		add(_("The history is empty"), FL_MENU_INACTIVE);
	for(const std::string &l : labels) add(l.c_str(), 0);
	if(!entries.empty()) {
		items.back().flags |= FL_MENU_DIVIDER;
		dividers++;
		add(_("Clear history"), 0);
	}
	const int count = static_cast<int>(items.size());
	items.push_back(Fl_Menu_Item{});

	/*
	 * A client is not told where its windows are, so FLTK can not turn the menu upwards
	 * by itself; and if the compositor moves it, the pointer is read in the wrong place.
	 * The applet asks for the place that fits: above a bottom panel, below a top one.
	 */
	fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
	const int menu_h = count * (fl_height() + Fl::menu_linespacing()) + dividers +
	                   2 * Fl::box_dy(FL_UP_BOX) + 2;
	edelib::Db db;
	const bool top = db.open_default() && db.get_long("panel.position", 1) == 0;

	menu_open = true;
	const Fl_Menu_Item *picked = items.data()->popup(x(), top ? y() + h() : y() - menu_h);
	menu_open = false;
	color(FL_BACKGROUND_COLOR);
	redraw();
	if(!picked) return;

	const size_t index = static_cast<size_t>(picked - items.data());
	if(index >= entries.size()) {
		if(!edclip::run({"cliphist", "wipe"}))
			fprintf(stderr, "%s", _("ede-applet-clipboard: the history could not be cleared\n"));
		return;
	}

	const edclip::Entry &e = entries[index];
	std::string content;
	/* the type is said so that wl-copy does not guess one that editors do not paste */
	const std::string type = e.image.empty() ? "text/plain" : "image/" + e.image;
	if(!edclip::run({"cliphist", "decode"}, e.id + "\t", &content) || content.empty() ||
	   !edclip::run({"wl-copy", "--type", type}, content))
		fprintf(stderr, "%s", _("ede-applet-clipboard: the entry could not be copied\n"));
}

int Clipboard::handle(int e) {
	if(applet_hover_handle(this, e)) return 1;

	switch(e) {
		case FL_PUSH:
			return 1;
		case FL_RELEASE:
			if(Fl::event_inside(this)) menu();
			return 1;
		/* reachable with Tab: Enter or Space open the menu */
		case FL_FOCUS:
		case FL_UNFOCUS:
			if(!Fl::visible_focus()) break;
			redraw();
			return 1;
		case FL_KEYBOARD:
			if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				menu();
				return 1;
			}
			break;
	}
	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Clipboard,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Clipboard history applet",
 "0.1",
 "empty",
 "Jose Reina Leon"
)
