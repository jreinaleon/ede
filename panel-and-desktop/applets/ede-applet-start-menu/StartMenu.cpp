// SPDX-FileCopyrightText: 2012 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012 Sanel Zukan
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include <filesystem>
#include <memory>
#include <string_view>
#include "Applet.h"

#include <time.h>
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Menu_Button.H>
#include <edelib/Debug.h>
#include <edelib/Nls.h>
#include <edelib/Debug.h>
#include <edelib/StrUtil.h>
#include <edelib/ForeignCallback.h>
#include <edelib/CompositorSession.h>

#include "XdgMenuReader.h"
#include "ede-icon.h"

/* by default is enabled */
#define EDE_PANEL_MENU_AUTOUPDATE 1

#ifdef EDE_PANEL_MENU_AUTOUPDATE
# include <edelib/DirWatch.h>
 EDELIB_NS_USING(DirWatch)
 EDELIB_NS_USING_LIST(4, (DW_CREATE,
						  DW_MODIFY,
						  DW_DELETE,
						  DW_RENAME))

 /* when menu needs to be update, after how long to do real update */
# define MENU_UPDATE_TIMEOUT 5.0
#endif

/* some of this code was ripped from Fl_Menu_Button.cxx */
class StartMenu : public Fl_Menu_Button {
private:
	struct MenuDeleter {
		void operator()(XdgMenuContent *m) const { xdg_menu_delete(m); }
	};
	std::unique_ptr<XdgMenuContent, MenuDeleter> mcontent, mcontent_pending;

	bool     menu_opened;
	/* under the EDE compositor the Super key arrives as a request, with any window focused */
	bool     compositor;

	void setup_menu(XdgMenuContent *m);
public:
	StartMenu();
	~StartMenu();

	void popup(void);
	void open_requested(void);
	void draw(void);
	int  handle(int e);

	void reload_menu(void);
};

#ifdef EDE_PANEL_MENU_AUTOUPDATE
static void menu_update_cb(void *data) {
	StartMenu *m = (StartMenu*)data;
	m->reload_menu();
	E_DEBUG(E_STRLOC ": Scheduled menu update done\n");
}

static void folder_changed_cb(const char *dir, const char *w, int flags, void *data) {
	StartMenu *m = (StartMenu*)data;

	if(w == NULL) w = "<none>";

	/* add timeout for update so all filesystem changes gets applied */
	if(std::string_view(w).ends_with(".desktop")) {
		E_DEBUG(E_STRLOC ": Scheduled menu update due changes inside inside '%s' folder ('%s':%i) in %i secs.\n", dir, w, flags, MENU_UPDATE_TIMEOUT);
		/* one reload, when the changes stop */
		Fl::remove_timeout(menu_update_cb, m);
		Fl::add_timeout(MENU_UPDATE_TIMEOUT, menu_update_cb, m);
	}
}
#endif

static void open_menu_cb(void *data) {
	((StartMenu*)data)->open_requested();
}

/* popup() runs its own event loop, so not from inside the callback that read the request */
static void open_request_cb(Fl_Window *, void *data) {
	Fl::remove_timeout(open_menu_cb, data);
	Fl::add_timeout(0, open_menu_cb, data);
}

StartMenu::StartMenu() : Fl_Menu_Button(0, 0, 80, 25, "EDE"), menu_opened(false), compositor(edelib::compositor_session()) {
	edelib::foreign_callback_add(window(), "ede-start-menu", open_request_cb, this);

	down_box(FL_NO_BOX);
	labelfont(FL_HELVETICA_BOLD);
	labelsize(14);
	image(ede_icon_image);

	tooltip(_("Click here to choose and start common programs"));

	/* load menu */
	mcontent.reset(xdg_menu_load());
	setup_menu(mcontent.get());

#ifdef EDE_PANEL_MENU_AUTOUPDATE	
	/*
	 * setup listeners on menu folders
	 * TODO: this list is constructed twice: the first time when menu was loaded and now
	 */
	StrList lst;
	xdg_menu_applications_location(lst);

	DirWatch::init();

	StrListIt it = lst.begin(), ite = lst.end();
	/* the directory of the user must be there to be watched: the menu editor writes in it */
	std::error_code ec;
	if(!lst.empty())
		std::filesystem::create_directories(lst.front(), ec);

	/* DW_RENAME: a file is saved by renaming a temporary one over it */
	for(; it != ite; ++it)
		DirWatch::add(it->c_str(), DW_CREATE | DW_MODIFY | DW_DELETE | DW_RENAME);

	DirWatch::callback(folder_changed_cb, this);
#endif
}

StartMenu::~StartMenu() {
	edelib::foreign_callback_remove(open_request_cb);
	Fl::remove_timeout(open_menu_cb, this);
#ifdef EDE_PANEL_MENU_AUTOUPDATE
	Fl::remove_timeout(menu_update_cb, this);
#endif

#ifdef EDE_PANEL_MENU_AUTOUPDATE
	DirWatch::shutdown();
#endif
}

void StartMenu::setup_menu(XdgMenuContent *m) {
	if(m == NULL) {
		menu(NULL);
		return;
	}

	Fl_Menu_Item *item = xdg_menu_to_fltk_menu(m);

	/* skip the first item, since it often contains only one submenu */
	if(item && item->submenu()) {
		menu(item + 1);
	} else {
		menu(item);
	}
}

/* the panel's space before its first applet */
#define EDGE_GAP 5

static StartMenu *pressed_menu_button = 0;

void StartMenu::draw(void) {
	if(!box() || type()) 
		return;

	draw_box(pressed_menu_button == this ? fl_down(box()) : box(), color());

	if(image()) {
		int X, Y, lw, lh;

		X = x() + 5;
		Y = (y() + h() / 2) - (image()->h() / 2);
		image()->draw(X, Y);

		X += image()->w() + 10;

		fl_font(labelfont(), labelsize());
		fl_color(labelcolor());
		fl_measure(label(), lw, lh, align());

		fl_draw(label(), X, Y, lw, lh, align(), 0, 0);
	} else {
		draw_label();
	}
}

void StartMenu::open_requested(void) {
	/* not twice, and not while the panel is folded */
	if(!menu_opened && box() && visible_r())
		popup();
}

void StartMenu::popup(void) {
	menu_opened = true;

	const Fl_Menu_Item *m;

	pressed_menu_button = this;
	redraw();

#if (FL_MAJOR_VERSION >= 1) && (FL_MINOR_VERSION >= 3)
	Fl_Widget *mb = this;
	Fl::watch_widget_pointer(mb);
#endif

	if(!box() || type())
		m = menu()->popup(Fl::event_x(), Fl::event_y(), label(), mvalue(), this);
	else
		/* the button leaves a small gap at the panel's edge: the menu starts at the edge itself */
		m = menu()->pulldown(x() <= EDGE_GAP ? 0 : x(), y(), w(), h(), 0, this);

	picked(m);
	pressed_menu_button = 0;
	/* picked() redraws only when something was chosen: without this the button stayed down */
	redraw();

#if (FL_MAJOR_VERSION >= 1) && (FL_MINOR_VERSION >= 3)
	Fl::release_widget_pointer(mb);
#endif

	menu_opened = false;
#ifdef EDE_PANEL_MENU_AUTOUPDATE
	/* if we have menu that wants to be updated, swap them as soon as menu window was closed */
	if(mcontent_pending) {
		/* the old one goes only after the button shows the new one */
		mcontent.swap(mcontent_pending);
		setup_menu(mcontent.get());
		mcontent_pending.reset();
	}
#endif
}

int StartMenu::handle(int e) {
	if(!menu() || !menu()->text)
		return 0;

	switch(e) {
		case FL_ENTER:
		case FL_LEAVE:
			return (box() && !type()) ? 1 : 0;
		case FL_PUSH:
			if(!box()) {
				if(Fl::event_button() != 3) 
					return 0;
			} else if(type()) {
				if(!(type() & (1 << (Fl::event_button() - 1))))
					return 0;
			}

			if(Fl::visible_focus()) 
				Fl::focus(this);

			popup();
			return 1;

		case FL_KEYBOARD:
			if(!box()) return 0;

			/* reached with the keyboard: open it like any menu button */
			if(Fl::focus() == this && (Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter || Fl::event_key() == FL_Down)) {
				popup();
				return 1;
			}

			/* 
			 * Win key will show the menu.
			 *
			 * In FLTK, Meta keys are equivalent to Alt keys. On other hand, eFLTK has them different, much
			 * the same as on M$ Windows. Here, I'm explicitly using hex codes, since Fl_Meta_L and Fl_Meta_R
			 * are unusable.
			 */
			if(!compositor && (Fl::event_key() == 0xffeb || Fl::event_key() == 0xffec)) {
				popup();
				return 1;
			}

			return 0;

		case FL_SHORTCUT:
			/*
			 * the Win key also when another widget of the panel has the focus (e.g. after
			 * the menu was closed by a click outside it): FLTK sends unused keys here
			 */
			if(!compositor && box() && (Fl::event_key() == 0xffeb || Fl::event_key() == 0xffec)) {
				popup();
				return 1;
			}

			if(Fl_Widget::test_shortcut()) { 
				popup();
				return 1;
			}

			return test_shortcut() != 0;

		case FL_FOCUS:
		case FL_UNFOCUS:
			if(box() && Fl::visible_focus()) {
				redraw();
				return 1;
			}

		default:
			return 0;
	}

	/* not reached */
	return 0;
}

void StartMenu::reload_menu(void) {
#ifdef EDE_PANEL_MENU_AUTOUPDATE
	if(menu_opened) {
		mcontent_pending.reset(xdg_menu_load());
	} else {
		mcontent.reset();
		mcontent.reset(xdg_menu_load());
		setup_menu(mcontent.get());
	}
#endif
}

EDE_PANEL_APPLET_EXPORT (
 StartMenu, 
 EDE_PANEL_APPLET_OPTION_ALIGN_LEFT,
 "Main menu",
 "0.2",
 "empty",
 "Sanel Zukan"
)
