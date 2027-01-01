// SPDX-FileCopyrightText: 2012-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012-2013 Sanel Zukan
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

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <string_view>
#include <edelib/Nls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <FL/fl_accessibility.H>
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>
#include <FL/Fl_Menu_Item.H>

#include <edelib/Debug.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <algorithm>
#include <list>
#include <vector>
#include <edelib/Resource.h>
#include <edelib/Db.h>
#include <edelib/ForeignCallback.h>
#include <cstdlib>
#include <fstream>
#include <edelib/Run.h>
#include <edelib/Util.h>
#include <edelib/StrUtil.h>

#include "Panel.h"
#include "Hider.h"
#include "DropDown.h"

/* empty space from left and right panel border */
#define INITIAL_SPACING 5

/* space between each applet */
#define DEFAULT_SPACING 5

/* default panel height */
#define DEFAULT_PANEL_H 35

/* automatic hiding: how long the panel must be left alone */
#define AUTOHIDE_TICK   0.25
#define AUTOHIDE_TICKS  3

/* with the drop-down, how many of the right side's applets stay in the panel */
#define APPLETS_BEFORE_DROP 3

#undef MIN
#undef MAX
#define MIN(x,y)  ((x) < (y) ? (x) : (y))
#define MAX(x,y)  ((x) > (y) ? (x) : (y))

using std::string;
using std::list;
EDELIB_NS_USING_LIST(2, (Resource,
						  str_trim))

typedef std::list<Fl_Widget*> WidgetList;
typedef std::list<Fl_Widget*>::iterator WidgetListIt;


/* horizontaly centers widget in the panel */
static void fix_widget_h(Fl_Widget *o, Panel *self) {
	int ph, wy, H = self->h() - 10;

	ph = self->panel_h() / 2;
	wy = ph - (H / 2);
	o->resize(o->x(), wy, o->w(), H);
}

static void add_from_list(WidgetList &lst, Panel *self, int &X, bool inc) {
	WidgetListIt it = lst.begin(), ite = lst.end();
	Fl_Widget    *o;

	while(it != ite) {
		o = *it;

		/* an applet with nothing to show (e.g. the pager without workspaces) takes no room */
		if(!o->visible() || o->w() <= 0) {
			o->position(X, o->y());
			self->add(o);
			it = lst.erase(it);
			continue;
		}

		/* 'inc == false' means we are going from right to left */
		if(!inc)
			X -= o->w();

		/* place it correctly */
		o->position(X, o->y());

		self->add(o);

		if(inc) {
			X += DEFAULT_SPACING;
			X += o->w();
		} else {
			X -= DEFAULT_SPACING;
		}

		it = lst.erase(it);
	}
}

/* the start menu was asked for (Super): a concealed panel has to be seen with it */
static void menu_request_cb(Fl_Window *, void *data) {
	((Panel*)data)->reveal();
}

Panel::Panel() : PanelWindow(300, 30, "ede-panel") {
	hider = NULL;
	drop = NULL;
	drop_button = NULL;

	clicked = 0; 
	vpos = PANEL_POSITION_BOTTOM;
	screen_x = screen_y = screen_w = screen_h = 0;
	width_perc = 100;
	autohide = concealed = keyboard_used = false;
	hidden_size = 4;
	hidden_color = FL_SELECTION_COLOR;
	idle_ticks = 0;

	box(FL_UP_BOX); 
	fl_accessible_name(this, _("Panel"));
	/* before the applets load, so it runs before the start menu opens */
	edelib::foreign_callback_add(this, "ede-start-menu", menu_request_cb, this);
	read_config();
	end();
}

Panel::~Panel() {
	Fl::remove_timeout(autohide_cb, this);
	edelib::foreign_callback_remove(menu_request_cb);
	delete drop;
}

/*
 * Which applets take no room, for the settings window to say so and move past them. A runtime
 * file, written only when the list changes.
 */
static void publish_hidden(const std::vector<std::string> &names) {
	static std::string written = "\n"; /* not a list: the first one is always written */
	std::string list;
	for(const std::string &name : names)
		list += name + '\n';
	const char *dir = getenv("XDG_RUNTIME_DIR");
	if(list == written || !dir)
		return;
	std::ofstream out(std::string(dir) + "/ede-panel-hidden", std::ios::trunc);
	out << list;
	if(out.flush())
		written = list;
}

/*
 * How much of the top and of the bottom of the screen the panel covers, for the desktop to
 * keep its icons out from under it: the desktop's own surface ignores exclusive zones.
 */
static void publish_area(bool top, int height) {
	const char *dir = getenv("XDG_RUNTIME_DIR");
	if(!dir)
		return;
	std::ofstream out(std::string(dir) + "/ede-panel-area", std::ios::trunc);
	out << (top ? height : 0) << ' ' << (top ? 0 : height) << '\n';
	out.close();
	edelib::foreign_callback_call("ede-desktop-area");
}

void Panel::read_config(void) {
	/* the defaults are in the package database (ede-core/data/defaults.sql) */
	edelib::Db db;
	if(!db.open_default())
		E_WARNING(_("%s: Unable to read the configuration: %s\n"), E_STRLOC, db.error().c_str());

	long tmp = db.get_long("panel.position", PANEL_POSITION_BOTTOM);
	vpos = (tmp == PANEL_POSITION_TOP) ? PANEL_POSITION_TOP : PANEL_POSITION_BOTTOM;

	tmp = db.get_long("panel.width", 100);
	if(tmp > 100) tmp = 100;
	else if(tmp < 10) tmp = 10;
	width_perc = (int)tmp;

	autohide = db.get_long("panel.autohide", 0) != 0;
	/* some of it has to stay, and not as much as the panel itself */
	hidden_size = (int)std::clamp(db.get_long("panel.hidden_size", 4), 1L, 20L);
	hidden_color = FL_SELECTION_COLOR;
	const std::string color = db.get("panel.hidden_color", "");
	unsigned int r, g, b;
	if(color.size() == 7 && sscanf(color.c_str(), "#%2x%2x%2x", &r, &g, &b) == 3)
		hidden_color = fl_rgb_color(r, g, b);

	/* small button on the right edge for panel sliding; first child, so rightmost */
	if(!hider) {
		Fl_Group::current(NULL);
		hider = new Hider();
	}
	insert(*hider, 0);
	if(!autohide && db.get_long("panel.hider", 1))
		hider->show();
	else
		hider->hide();

	const bool dropdown = db.get_long("panel.dropdown", 0) != 0;
	if(dropdown && !drop_button) {
		Fl_Group::current(NULL);
		drop_button = new DropButton();
		drop_button->callback(drop_cb, this);
		drop = new DropDown(this);
		Fl_Group::current(NULL);
		add(drop_button);
	} else if(!dropdown && drop_button) {
		remove(drop_button);
		delete drop_button;
		/* its applets go back to the panel when they are set below */
		while(drop->children())
			add(drop->child(0));
		delete drop;
		drop_button = NULL;
		drop = NULL;
	}
	if(drop_button)
		drop_button->direction(vpos == PANEL_POSITION_TOP);

	std::string applets = db.get("panel.applets", "");
	load_applets(applets.c_str());
}

/*
 * The surface is made again: that is the one way to change its edge, and it also gives
 * every applet, new or old, the hide and show events that start and stop its work.
 */
void Panel::apply_config(void) {
	Fl::remove_timeout(autohide_cb, this);
	concealed = keyboard_used = false;
	if(hider && hider->panel_hidden())
		hider->panel_show();
	clicked = 0;
	close_drop();

	bool was_shown = shown();
	if(was_shown)
		PanelWindow::hide();

	read_config();

	if(was_shown)
		show();
}

void Panel::do_layout(void) {
	E_RETURN_IF_FAIL(children() > 0);

	Fl_Widget     *o;
	unsigned long  opts;
	int            X, resizable_n = 0, fixed_w = 0;

	WidgetList left, right, center, unmanaged;
	std::vector<Fl_Widget*> stretch;

	/* the hider, the applets in their order (some may be in the drop-down), the rest */
	std::vector<Fl_Widget*> ordered;
	if(hider)
		ordered.push_back(hider);
	mgr.widgets(ordered);
	for(int i = 0; i < children(); i++) {
		unsigned long unused;
		if(child(i) != hider && child(i) != drop_button && !mgr.get_applet_options(child(i), unused))
			ordered.push_back(child(i));
	}

	std::vector<Fl_Widget*> overflow;
	int counted = 0;
	bool button_placed = false;

	for(Fl_Widget *item : ordered) {
		o = item;

		/* first resize it to some reasonable height and center it vertically */
		fix_widget_h(o, this);

		/* manage hider specifically */
		if(hider && o == hider) {
			right.push_back(o);
			continue;
		}

		/* could be slow, but I'm relaying how number of loaded applets will not be that large */
		if(!mgr.get_applet_options(o, opts)) {
			/* here are put widgets not loaded as applets */
			unmanaged.push_back(o);
			continue;
		}

		if(opts & EDE_PANEL_APPLET_OPTION_RESIZABLE_H)
			stretch.push_back(o);

		if(opts & EDE_PANEL_APPLET_OPTION_ALIGN_LEFT) {
			/* first item will be most leftest */
			left.push_back(o);
			continue;
		}

		if(opts & EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT) {
			/* from the fourth one with something to show on (an empty tray is 1 wide), into the drop-down */
			if(drop && !(opts & EDE_PANEL_APPLET_OPTION_KEEP) && o->visible() && o->w() > 1 &&
			   ++counted > APPLETS_BEFORE_DROP) {
				if(!button_placed) {
					fix_widget_h(drop_button, this);
					right.push_back(drop_button);
					button_placed = true;
				}
				overflow.push_back(o);
				continue;
			}

			/* first item will be most rightest */
			right.push_back(o);
			continue;
		}

		/* rest of them */
		center.push_back(o);
	}

	/* applets that leave the drop-down start working again, if it was closed */
	if(drop) {
		for(Fl_Widget *item : ordered) {
			bool stays = false;
			for(Fl_Widget *d : overflow)
				if(d == item) stays = true;
			if(stays || item->parent() != drop)
				continue;
			add(item);
			if(shown() && !drop->shown())
				item->handle(FL_SHOW);
		}

		for(Fl_Widget *item : overflow)
			if(item->parent() != drop)
				drop->add(item);

		if(button_placed)
			drop_button->show();
		else {
			drop_button->hide();
			add(drop_button);
			close_drop();
		}
		drop->arrange(overflow);
	}

	left.splice(left.end(), center);
	left.splice(left.end(), unmanaged);

	/* 
	 * add() moves each widget to the end of the group, so the array ends up ordered
	 * by side. The right side is placed first: what it leaves is for the left one.
	 */
	std::vector<Fl_Widget*> left_order(left.begin(), left.end());

	X = w() - INITIAL_SPACING;
	add_from_list(right, this, X, false);
	const int free_end = X;

	auto stretched = [&stretch](Fl_Widget *w) {
		for(Fl_Widget *s : stretch)
			if(s == w) return true;
		return false;
	};

	for(Fl_Widget *item : left_order) {
		if(!item->visible())
			continue;
		if(stretched(item))
			resizable_n++;
		else if(item->w() > 0)
			fixed_w += item->w() + DEFAULT_SPACING;
	}

	/* what stretches shares what the others leave, wherever it is in the order */
	int share = 0;
	if(resizable_n) {
		share = (free_end - INITIAL_SPACING - fixed_w) / resizable_n - DEFAULT_SPACING;
		if(share < 0) share = 0;
	}

	X = INITIAL_SPACING;
	for(Fl_Widget *item : left_order) {
		bool grows = item->visible() && stretched(item);
		if(grows)
			item->resize(X, item->y(), share, item->h());
		else
			item->position(X, item->y());
		add(item);

		if(item->visible() && (grows || item->w() > 0))
			X += item->w() + DEFAULT_SPACING;
	}

	/* keep the drawing and keyboard order: the left side first */
	for(Fl_Widget *item : std::vector<Fl_Widget*>(array(), array() + children())) {
		bool is_left = false;
		for(Fl_Widget *l : left_order)
			if(l == item) is_left = true;
		if(!is_left)
			add(item);
	}

	publish_hidden(mgr.hidden());

	int edge, from_right;
	if(drop && drop->shown() && drop_position(edge, from_right))
		drop->place(vpos == PANEL_POSITION_TOP, edge, from_right);
}

/* where the drop-down goes: next to the panel, centered on the arrow */
bool Panel::drop_position(int &edge, int &right) {
	if(!drop_button || !drop_button->visible())
		return false;

	edge = h();
	/* a narrower panel is centered on the screen */
	const int beside = (width_perc < 100 && screen_w > w()) ? (screen_w - w()) / 2 : 0;
	right = beside + w() - (drop_button->x() + drop_button->w() / 2) - drop->w() / 2;
	if(right < 0)
		right = 0;
	return true;
}

void Panel::close_drop(void) {
	if(drop)
		drop->close();
}

void Panel::drop_cb(Fl_Widget *, void *data) {
	Panel *p = (Panel*)data;
	int edge, right;
	if(p->drop->shown())
		p->drop->close();
	else if(p->drop_position(edge, right))
		p->drop->open(p->vpos == PANEL_POSITION_TOP, edge, right);
}

void Panel::show(void) {
	if(shown()) return;
	update_size_and_pos(true);
}

/*
 * A new width comes from the configure event of the layer surface (screen resolution
 * changed). Applets keep their sizes and are
 * laid out again instead of being scaled.
 */
void Panel::resize(int X, int Y, int W, int H) {
	bool sized = (W != w() || H != h());

	Fl_Widget *r = resizable();
	resizable(NULL);
	PanelWindow::resize(X, Y, W, H);
	resizable(r);

	bool collapsed = hider && hider->panel_hidden();

	/*
	 * Across the screen the configured width is the output's logical width: keep it for
	 * the Hider's margin. Fl::screen_xywh() is only read at startup and does not follow
	 * resolution or output scale changes (with a fractional scale it is not even logical).
	 */
	if(sized && width_perc >= 100 && !collapsed)
		screen_w = W;

	/* while collapsed by the Hider only the Hider is shown: nothing to lay out */
	if(sized && children() > 0 && !collapsed) {
		do_layout();
		redraw();
	}
}

void Panel::hide(void) {
	close_drop();
	/* clear loaded widgets */
	mgr.clear(this);

	/* clear whatever was left out, but was not part of applet manager */
	clear();
	hider = NULL;
	drop_button = NULL;
	delete drop;
	drop = NULL;

	Fl_Window::hide();
}

/* lays the panel out for the screen size; 'create' also creates and shows the layer surface */
void Panel::update_size_and_pos(bool create) {
	int X, Y, W, H;
	Fl::screen_xywh(X, Y, W, H);

	/*
	 * Without an output (after a console switch, until the screen comes back) FLTK reports
	 * a screen of 0x0 with scale 0, and the layer surface would be asked for size 0x0: a
	 * compositor that does not reject it gives the panel the whole output. Create nothing;
	 * the caller tries again later.
	 */
	if(create && (W <= 0 || H <= 0))
		return;

	screen_x = X;
	screen_y = Y;
	screen_w = W;
	screen_h = H;

	/* calculate panel percentage width if given */
	if(width_perc < 100)
		W = (width_perc * screen_w) / 100;

	/* set size as soon as possible, since do_layout() depends on it */
	size(W, DEFAULT_PANEL_H);
	do_layout();

	if(!create) return;

	/*
	 * A layer surface anchored to the top or bottom edge; across the screen it reserves
	 * its height (exclusive zone), otherwise the compositor centers it. Without
	 * layer-shell in the compositor it is an ordinary window.
	 */
	int anchor = (vpos == PANEL_POSITION_BOTTOM) ? FL_WL_ANCHOR_BOTTOM : FL_WL_ANCHOR_TOP;
	int zone = 0;
	if(width_perc >= 100) {
		anchor |= FL_WL_ANCHOR_LEFT | FL_WL_ANCHOR_RIGHT;
		/* a panel that hides leaves the whole screen to the windows */
		if(!autohide)
			zone = DEFAULT_PANEL_H;
	}
	fl_wl_layer_window(this, FL_WL_LAYER_TOP, anchor, zone, FL_WL_KEYBOARD_ON_DEMAND, "ede-panel");
	/* also a narrow panel, which reserves no room for windows, hides what is under it */
	publish_area(vpos == PANEL_POSITION_TOP, autohide ? 0 : DEFAULT_PANEL_H);
	/* a surface made again starts on the screen */
	fl_wl_layer_set_margin(this, 0, 0, 0, 0);
	concealed = false;
	Fl_Window::show();

	Fl::remove_timeout(autohide_cb, this);
	idle_ticks = 0;
	if(autohide)
		Fl::add_timeout(AUTOHIDE_TICK, autohide_cb, this);
}

/* the pointer, a popup, a drag or the keyboard is on the panel */
bool Panel::in_use(void) const {
	Fl_Widget *below = Fl::belowmouse();
	if(below && (below == this || below->window() == this))
		return true;
	if(Fl::grab() || Fl::pushed())
		return true;
	/* another window of the panel: a menu, a popup or a tooltip */
	for(Fl_Window *win = Fl::first_window(); win; win = Fl::next_window(win))
		if(win != this)
			return true;
	Fl_Widget *focus = Fl::focus();
	return keyboard_used && focus && (focus == this || focus->window() == this);
}

void Panel::set_concealed(bool c) {
	concealed = c;
	const int off = c ? -(DEFAULT_PANEL_H - hidden_size) : 0;
	const bool top = (vpos == PANEL_POSITION_TOP);
	fl_wl_layer_set_margin(this, top ? off : 0, 0, top ? 0 : off, 0);
	redraw();
}

/* the strip a concealed panel leaves is painted in a colour of its own */
void Panel::draw(void) {
	PanelWindow::draw();
	if(concealed)
		fl_rectf(0, vpos == PANEL_POSITION_TOP ? h() - hidden_size : 0, w(), hidden_size, hidden_color);
}

void Panel::reveal(void) {
	if(!autohide || !shown())
		return;
	idle_ticks = -AUTOHIDE_TICKS; /* what asked for it may take a moment to show */
	if(concealed) {
		set_concealed(false);
		Fl::add_timeout(AUTOHIDE_TICK, autohide_cb, this);
	}
}

void Panel::autohide_cb(void *data) {
	Panel *p = (Panel*)data;
	if(!p->autohide || !p->shown() || p->concealed)
		return;

	if(p->in_use()) {
		if(p->idle_ticks > 0) p->idle_ticks = 0;
	} else if(++p->idle_ticks >= AUTOHIDE_TICKS) {
		p->keyboard_used = false;
		p->set_concealed(true);
		return;
	}
	Fl::repeat_timeout(AUTOHIDE_TICK, autohide_cb, data);
}

/* a right click shows the panel's menu, unless an applet has a use for it there */
bool Panel::menu_wanted(void) {
	/* the applet is the panel's direct child that holds what was clicked */
	Fl_Widget *applet = clicked;
	while(applet && applet != this && applet->parent() != this)
		applet = applet->parent();
	if(!applet || applet == this || applet == hider)
		return true;

	unsigned long opts = 0;
	if(!mgr.get_applet_options(applet, opts) || !(opts & EDE_PANEL_APPLET_OPTION_RIGHT_CLICK))
		return true;

	Fl_Group *g = applet->as_group();
	if(!g)
		return false;
	for(int i = 0; i < g->children(); i++)
		if(g->child(i)->visible() && Fl::event_inside(g->child(i)))
			return false;
	return true;
}

/*
 * Closes the popups of the applets (volume, calendar...). A click on the panel does not
 * dismiss them by itself, and a menu or popup opened meanwhile would hang from them: FLTK
 * places it on the last window shown.
 */
void Panel::close_popups(void) {
	std::vector<Fl_Window*> open;
	for(Fl_Window *w = Fl::first_window(); w; w = Fl::next_window(w))
		if(w != this && w != drop)
			open.push_back(w);
	for(Fl_Window *w : open)
		w->hide();
	if(!open.empty())
		Fl::first_window(this);
}

void Panel::show_menu(int X) {
	close_popups();
	Fl_Menu_Item items[] = {
		{ _("Panel settings...") },
		{ 0 }
	};

	/*
	 * A client is not told where its windows are, so FLTK can not turn the menu upwards
	 * by itself: its height is computed here.
	 */
	fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
	const int menu_h = fl_height() + Fl::menu_linespacing() + 6;
	const Fl_Menu_Item *picked = items->popup(X, vpos == PANEL_POSITION_TOP ? h() : -menu_h);
	if(picked)
		edelib::run_async("ede-panel-conf");
}

int Panel::handle(int e) {
	switch(e) {
		case FL_ENTER:
		case FL_MOVE:
			reveal();
			break;

		case FL_FOCUS:
			/* Ctrl+Alt+Tab: the keyboard arrives while the pointer is elsewhere */
			if(!Fl::belowmouse() || (Fl::belowmouse() != this && Fl::belowmouse()->window() != this)) {
				keyboard_used = true;
				reveal();
			}
			break;

		case EDE_PANEL_EVENT_RELAYOUT:
			do_layout();
			redraw();
			return 1;

		case FL_PUSH:
			keyboard_used = false;
			reveal();
			close_popups();
			/* a click elsewhere on the panel closes the drop-down */
			if(drop && drop_button->visible() && !Fl::event_inside(drop_button))
				close_drop();
			clicked = Fl::belowmouse();

			/*
			 * After a pointer enter without motion (sway, or a window closed under a still
			 * pointer) FLTK leaves belowmouse on the panel itself: find the applet by position.
			 */
			if(!clicked || clicked == this || !contains(clicked)) {
				clicked = 0;
				for(int i = children() - 1; i >= 0; i--) {
					Fl_Widget *o = child(i);
					if(o->visible() && Fl::event_inside(o)) {
						clicked = o;
						break;
					}
				}
			}

			if(Fl::event_button() == FL_RIGHT_MOUSE && menu_wanted()) {
				clicked = 0;
				show_menu(Fl::event_x());
				return 1;
			}

			if(clicked && clicked->takesevents())
				clicked->handle(e);
			return 1;

		case FL_RELEASE:
			if(clicked && clicked->takesevents()) {
				clicked->handle(e);
				clicked = 0;
			}

			return 1;

		case FL_KEYBOARD:
			keyboard_used = true;
			if(Fl::event_key() == FL_Menu) {
				show_menu(INITIAL_SPACING);
				return 1;
			}
			[[fallthrough]];
		case FL_SHORTCUT:
			/*
			 * do not quit on Esc key; FLTK sends an unused Esc as FL_SHORTCUT and then closes the
			 * window, which ended the whole panel when Esc was pressed with the panel focused
			 */
			if(Fl::event_key() == FL_Escape)
				return 1;
			/* fallthrough */
	}

	return Fl_Window::handle(e);
}

void Panel::load_applets(const char *applets) {
	std::string dir = Resource::find_data("panel-applets");
	E_RETURN_IF_FAIL(!dir.empty());
	
	E_RETURN_IF_FAIL(applets != NULL);

#ifdef EDE_PANEL_LOCAL_APPLETS
	/* only for testing, so path separator is hardcoded */
	dir = "./applets/" + dir;
#endif

	/* comma separated names, with any blanks around them */
	std::vector<std::string> names;
	std::string_view rest(applets);
	while(!rest.empty()) {
		std::size_t comma = rest.find(',');
		std::string_view tok = rest.substr(0, comma);
		rest.remove_prefix(comma == std::string_view::npos ? rest.size() : comma + 1);

		std::size_t first = tok.find_first_not_of(" \t\r\n");
		if(first == std::string_view::npos)
			continue;
		tok = tok.substr(first, tok.find_last_not_of(" \t\r\n") - first + 1);
		names.emplace_back(tok);
	}

	mgr.set(this, dir, names);
}

void Panel::collapse(bool c, int keep_w) {
	close_drop();
	/*
	 * The layer surface is anchored to both sides: a left margin leaves only the
	 * Hider visible at the right edge; the exclusive zone goes away meanwhile.
	 */
	int margin = c ? screen_w - keep_w : 0;
	if(margin < 0) margin = 0;
	fl_wl_layer_set_margin(this, 0, 0, 0, margin);
	fl_wl_layer_set_exclusive_zone(this, (c || width_perc < 100 || autohide) ? 0 : DEFAULT_PANEL_H);
}
