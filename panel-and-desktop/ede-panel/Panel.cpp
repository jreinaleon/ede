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

#include <edelib/Debug.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <edelib/Resource.h>
#include <edelib/Db.h>
#include <edelib/Util.h>
#include <edelib/StrUtil.h>

#include "Panel.h"
#include "Hider.h"

/* empty space from left and right panel border */
#define INITIAL_SPACING 5

/* space between each applet */
#define DEFAULT_SPACING 5

/* default panel height */
#define DEFAULT_PANEL_H 35

#define APPLET_EXTENSION ".so"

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


inline bool intersects(Fl_Widget *o1, Fl_Widget *o2) {
	    return (MAX(o1->x(), o2->x()) <= MIN(o1->x() + o1->w(), o2->x() + o2->w()) &&
	            MAX(o1->y(), o2->y()) <= MIN(o1->y() + o1->h(), o2->y() + o2->h()));
}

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

#if 0
static void move_widget(Panel *self, Fl_Widget *o, int &sx, int &sy) {
	int tx, ty, px, py;
	Fl_Widget *const *a;

	tx = Fl::event_x() - sx;
	ty = Fl::event_y() - sy;

	px = o->x() + tx;
	py = o->y() + ty;

	/* check the bounds */
	if(px < 0)
		px = 0;
	if(px + o->w() > self->panel_w())
		px = self->panel_w() - o->w();
	if(py < 0)
		py = 0;
	if(py + o->h() > self->y() + self->panel_h())
		py = self->y() + self->panel_h() - o->h();
	if(py + o->h() > self->panel_h())
		py = self->panel_h() - o->h();

	/* o->position(px, py); */
	o->position(px, o->y());

	/* find possible collision and move others */
	a = self->array();
	for(int i = self->children(); i--; ) {
		if(o == a[i])
			continue;

		if(intersects(a[i], o)) {
			px = a[i]->x() + tx;
			py = a[i]->y() + ty;

			/* check the bounds */
			if(px < 0)
				px = 0;
			if(px + o->w() > self->panel_w())
				px = self->panel_w() - o->w();
			if(py < 0)
				py = 0;
			if(py + o->h() > self->y() + self->panel_h())
				py = self->y() + self->panel_h() - o->h();
			if(py + o->h() > self->panel_h())
				py = self->panel_h() - o->h();

			/* a[i]->position(px, py); */
			a[i]->position(px, a[i]->y());
		}
	}

	/* update current position */
	sx = Fl::event_x();
	sy = Fl::event_y();

	o->parent()->redraw();
}
#endif

Panel::Panel() : PanelWindow(300, 30, "ede-panel") {
	hider = NULL;

	clicked = 0; 
	sx = sy = 0;
	vpos = PANEL_POSITION_BOTTOM;
	screen_x = screen_y = screen_w = screen_h = 0;
	width_perc = 100;
	can_move_widgets = false;

	box(FL_UP_BOX); 
	fl_accessible_name(this, _("Panel"));
	read_config();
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

	/* small button on the right edge for panel sliding */
	if(db.get_long("panel.hider", 1)) {
		if(!hider) {
			hider = new Hider();
			add(hider);
		}

		/* in case was hidden before */
		hider->show();
	} else {
		if(hider) hider->hide();
	}

	std::string applets = db.get("panel.applets", "");
	load_applets(applets.c_str());
}

void Panel::save_config(void) {
	edelib::Db db;
	if(!db.open_default(true) || !db.set("panel.position", std::to_string(vpos)))
		E_WARNING(_("%s: Unable to save the panel position: %s\n"), E_STRLOC, db.error().c_str());
}

void Panel::do_layout(void) {
	E_RETURN_IF_FAIL(children() > 0);

	Fl_Widget     *o;
	unsigned long  opts;
	[[maybe_unused]] unsigned int lsz; /* only checked by E_ASSERT */
	int            X, W, free_w;

	WidgetList left, right, center, unmanaged, resizable_h;

	for(int i = 0; i < children(); i++) {
		o = child(i);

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
			resizable_h.push_back(o);

		if(opts & EDE_PANEL_APPLET_OPTION_ALIGN_LEFT) {
			/* first item will be most leftest */
			left.push_back(o);
			continue;
		}

		if(opts & EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT) {
			/* first item will be most rightest */
			right.push_back(o);
			continue;
		}

		/* rest of them */
		center.push_back(o);
	}

	/* make sure we at the end have all widgets, so we can overwrite group array */
	lsz = left.size() + center.size() + right.size() + unmanaged.size();
	E_ASSERT(lsz == (unsigned int)children() && "Size of layout lists size not equal to group size");

	X = INITIAL_SPACING;

	/* 
	 * Call add() on each element, processing lists in order. add() will remove element
	 * in group array and put it at the end of array. At the end, we should have array ordered by
	 * layout flags.
	 */
	add_from_list(left, this, X, true);
	add_from_list(center, this, X, true);
	add_from_list(unmanaged, this, X, true);

	free_w = X;

	/* elements right will be put from starting from the right panel border */
	X = w() - INITIAL_SPACING;
	add_from_list(right, this, X, false);

	/* 
	 * Code for horizontal streching. 
	 *
	 * FIXME: This code pretty sucks and need better rewrite in the future.
	 * To work properly, applets that will be streched must be successive or everything will be
	 * messed up. Also, applets that are placed right2left does not work with it; they will be resized to right.
	 */
	if(resizable_h.empty())
		return;

	/* calculate free space for horizontal alignement, per item in resizable_h list */
	free_w = (X - free_w) / resizable_h.size();
	if(!free_w) free_w = 0;

	/* 
	 * since add_from_list() will already reserve some space by current child width and default spacing,
	 * those values will be used again or holes will be made
	 */
	WidgetListIt it = resizable_h.begin(), ite = resizable_h.end();
	o = resizable_h.front();
	X = o->x();

	while(it != ite) {
		o = *it;

		W = o->w() + free_w;
		o->resize(X, o->y(), W, o->h());
		X += W + DEFAULT_SPACING;

		it = resizable_h.erase(it);
	}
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
	/* clear loaded widgets */
	mgr.clear(this);

	/* clear whatever was left out, but was not part of applet manager */
	clear();

	save_config();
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
		zone = DEFAULT_PANEL_H;
	}
	fl_wl_layer_window(this, FL_WL_LAYER_TOP, anchor, zone, FL_WL_KEYBOARD_ON_DEMAND, "ede-panel");
	Fl_Window::show();
}

int Panel::handle(int e) {
	switch(e) {
		case EDE_PANEL_EVENT_RELAYOUT:
			do_layout();
			redraw();
			return 1;

		case FL_PUSH:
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

			if(clicked && clicked->takesevents())
				clicked->handle(e);

			/* record push position for possible child drag */
			sx = Fl::event_x();
			sy = Fl::event_y();
			return 1;

		case FL_RELEASE:
			if(clicked && clicked->takesevents()) {
				clicked->handle(e);
				clicked = 0;
			}

			return 1;

		case FL_KEYBOARD:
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
	mgr.clear(this);

	std::string dir = Resource::find_data("panel-applets");
	E_RETURN_IF_FAIL(!dir.empty());
	
	E_RETURN_IF_FAIL(applets != NULL);

	/* comma separated names, with any blanks around them */
	std::string_view rest(applets);
	while(!rest.empty()) {
		std::size_t comma = rest.find(',');
		std::string_view tok = rest.substr(0, comma);
		rest.remove_prefix(comma == std::string_view::npos ? rest.size() : comma + 1);

		std::size_t first = tok.find_first_not_of(" \t\r\n");
		if(first == std::string_view::npos)
			continue;
		tok = tok.substr(first, tok.find_last_not_of(" \t\r\n") - first + 1);

#ifndef EDE_PANEL_LOCAL_APPLETS
		std::string path = dir + "/";
#else
		/* only for testing, so path separator is hardcoded */
		std::string path = "./applets/" + dir + "/";
#endif
		path.append(tok).append(APPLET_EXTENSION);
		mgr.load(path.c_str());
	}

	mgr.fill_group(this);
}

void Panel::collapse(bool c, int keep_w) {
	/*
	 * The layer surface is anchored to both sides: a left margin leaves only the
	 * Hider visible at the right edge; the exclusive zone goes away meanwhile.
	 */
	int margin = c ? screen_w - keep_w : 0;
	if(margin < 0) margin = 0;
	fl_wl_layer_set_margin(this, 0, 0, 0, margin);
	fl_wl_layer_set_exclusive_zone(this, (c || width_perc < 100) ? 0 : DEFAULT_PANEL_H);
}
