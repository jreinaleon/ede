// SPDX-FileCopyrightText: 2006-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2006-2013 Sanel Zukan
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
#include <config.h>
#endif

#define FL_LIBRARY 1

#include <FL/Fl.H>
#include <algorithm>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>
#include <edelib/Debug.h>
#include <edelib/IconLoader.h>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Multi_Label.H>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

#include "Trash.h"
#include "DesktopIcon.h"
#include "Desktop.h"

/* label offset from icon y() + h(), so selection box can be drawn nicely */
#define LABEL_OFFSET 2

/* minimal icon sizes */
#define ICON_SIZE_MIN_W 48
#define ICON_SIZE_MIN_H 48

/* spaces around box in case of large/small icons */
#define OFFSET_W 16
#define OFFSET_H 16

EDELIB_NS_USING(IconLoader)
using std::string;
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(shell_quote)
EDELIB_NS_USING(ask)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(input)
EDELIB_NS_USING(ICON_SIZE_TINY)
EDELIB_NS_USING(ICON_SIZE_HUGE)

static void open_cb(Fl_Widget*, void* d);
static void edit_cb(Fl_Widget*, void* d);
static void rename_cb(Fl_Widget*, void* d);
static void delete_cb(Fl_Widget*, void* d);

enum { MENU_OPEN, MENU_EDIT, MENU_RENAME, MENU_DELETE };

/* label storage for the icons of the menu (the menu keeps a pointer to it) */
static Fl_Multi_Label icon_menu_ml[MENU_DELETE + 1];

/*
 * FLTK 1.4 menu items have no image: an icon and a text are drawn with a
 * multi label (image on the left, text on the right). The first call keeps the
 * text; later calls only change the image.
 */
static void set_menu_icon(Fl_Menu_Item *item, Fl_Multi_Label *ml, const Fl_Image *img) {
	if(!img) return;
	if(item->labeltype_ != FL_MULTI_LABEL) {
		ml->labelb = item->text;
		ml->typeb = FL_NORMAL_LABEL;
		item->multi_label(ml);
	}
	ml->typea = FL_IMAGE_LABEL;
	ml->labela = (const char*)img;
}

static void empty_trash_cb(Fl_Widget*, void*) {
	if(!ask(_("Everything in the trash will be permanently deleted. Are you sure?")))
		return;

	std::string error;
	if(!trash_empty(error))
		alert(_("Unable to empty the trash: %s"), error.c_str());
}

static Fl_Menu_Item home_menu[] = {
	{N_("&Open"),      0, open_cb, 0},
	{0}
};

static Fl_Menu_Item trash_menu[] = {
	{N_("&Open"),        0, open_cb, 0},
	{N_("&Empty trash"), 0, empty_trash_cb, 0},
	{0}
};

static Fl_Menu_Item icon_menu[] = {
	{N_("&Open"),      0, open_cb, 0},
	{N_("&Edit"),      0, edit_cb, 0},
	{N_("&Rename..."), 0, rename_cb, 0},
	{N_("&Delete"),    0, delete_cb, 0},
	{0}
};

#if 0
static Fl_Menu_Item icon_trash_menu[] = {
	{N_("&Open"),       0, 0},
	{N_("&Properties"), 0, 0, 0, FL_MENU_DIVIDER},
	{N_("&Empty"),      0, 0},
	{0}
};
#endif

static void open_cb(Fl_Widget*, void* d) {
	DesktopIcon *o = (DesktopIcon*)d;
	/* run .desktop file directly, since it can contain startup details; a folder opens in the file manager */
	/* the trash folder may not exist yet */
	if(o->get_icon_type() == DESKTOP_ICON_TYPE_TRASH)
		trash_files_dir();
	o->open_target();
}

static void edit_cb(Fl_Widget*, void* d) {
	DesktopIcon *di = (DesktopIcon*)d;
	((Desktop*)di->parent())->edit_icon(di);
}

static void rename_cb(Fl_Widget*, void* d) {
	DesktopIcon *di = (DesktopIcon*)d;

	const char *new_name = input(_("New name:"), di->label());
	if(!new_name || !*new_name || strcmp(new_name, di->label()) == 0) return;

	/* the dialog may have run for a while: copy the name before the next one */
	std::string name = new_name;
	((Desktop*)di->parent())->rename_icon(di, name.c_str());
}

static void delete_cb(Fl_Widget*, void* d) {
	DesktopIcon *di = (DesktopIcon*)d;

	if(ask(_("Move this icon to the trash?")))
		((Desktop*)di->parent())->remove_icon(di, true);
}

DesktopIcon::DesktopIcon(const char *l, int W, int H) : Fl_Widget(1, 1, W, H, l) {
	papers = false;
	box(FL_FLAT_BOX);
	color(FL_RED);
	label(l);
	align(FL_ALIGN_WRAP);
	
	/* default values unless given explicitly */
	labelfont(FL_HELVETICA);
	labelsize(12);
	
	lwidth = lheight = 0;
	focused = false;

	ede_translate_menu(home_menu);
	ede_translate_menu(trash_menu);
	ede_translate_menu(icon_menu);
	set_menu_icon(&icon_menu[MENU_DELETE], &icon_menu_ml[MENU_DELETE], IconLoader::get("edit-delete", ICON_SIZE_TINY));
}

DesktopIcon::~DesktopIcon() {
}

void DesktopIcon::set_image(const char *name) {
	E_RETURN_IF_FAIL(IconLoader::inited());

	/* if not name give, use false name to trick IconLoader to use fallback icons */
	if(!name) name = "THIS-ICON-DOES-NOT-EXISTS";
	E_RETURN_IF_FAIL(IconLoader::set(this, name, ICON_SIZE_HUGE));
	darker_img.reset(); /* made again from the new image */

	/* fetch image object for sizes */
	Fl_Image *img = image();

	int img_w = img->w(),
		img_h = img->h();

	/* resize box if icon is larger */
	if(img_w > ICON_SIZE_MIN_W || img_h > ICON_SIZE_MIN_H)
		size(img_w + OFFSET_W, img_h + OFFSET_H);
}

void DesktopIcon::set_tooltip(const char *tip) {
#if (FL_MAJOR_VERSION >= 1) && (FL_MINOR_VERSION >= 3)
	copy_tooltip(tip);
#else
	/*
	 * in versions prior 1.3, copy_tooltip didn't exist and there wasn't any
	 * way to store tooltip without manually managing the storage
	 */
	if(tip) {
		ttip = tip;
		tooltip(ttip.c_str());
	} else {
		tooltip(tip);
	}
#endif
}

void DesktopIcon::update_label_font_and_size(void) {
	E_RETURN_IF_FAIL(opts != 0);

	labelfont(opts->label_font);
	labelsize(opts->label_fontsize);
    lwidth  = opts->label_maxwidth;
    lheight = 0;
	
	/*
	 * make sure current font size/type is set (internaly to fltk)
	 * so fl_measure() can correctly calculate label width and height
	 */
	int old = fl_font(), old_sz = fl_size();

	fl_font(labelfont(), labelsize());
	fl_measure(label(), lwidth, lheight, align());
	fl_font(old, old_sz);

    lwidth  += 12;
	lheight += 5;
}

bool DesktopIcon::label_area(int &X, int &Y, int &W, int &H) {
	if(!opts || !opts->label_visible) return false;
	/* as draw() */
	X = x() + w() - (w() / 2) - (lwidth / 2);
	Y = y() + h() + LABEL_OFFSET;
	W = lwidth;
	H = lheight;
	return true;
}

void DesktopIcon::fix_position(int X, int Y) {
	int dx = parent()->x(),
		dy = parent()->y(),
		dw = parent()->w(),
		dh = parent()->h();

	if(X < dx) X = dx;
	if(Y < dy) Y = dy;
	if(X + w() > dw) X = (dx + dw) - w();
	if(Y + h() > dh) Y = (dy + dh) - h();

	position(X, Y);
}

/* the icon itself follows the pointer (a Wayland client cannot place a separate window) */
void DesktopIcon::drag(int x, int y, bool apply) {
	if(apply) fix_position(x, y);
	else      position(x, y);
	if(parent()) parent()->redraw();
}

/* used only in Desktop::move_selection */
int DesktopIcon::drag_icon_x(void) {
	return x();
}

int DesktopIcon::drag_icon_y(void) {
	return y();
}
	
void DesktopIcon::fast_redraw(void) {
	/*
	 * The icon box and its label, which is centered below it and can be wider: the old code
	 * took the label as starting at the icon's left edge, so the left part of a wide label
	 * (and of its dotted selection frame) stayed on screen after deselecting it.
	 */
	int X1 = x(), X2 = x() + w(), Y2 = y() + h();
	int lx, ly, lw, lh;
	if(label_area(lx, ly, lw, lh)) {
		X1 = std::min(X1, lx);
		X2 = std::max(X2, lx + lw);
		Y2 = std::max(Y2, ly + lh);
	}

	/* 2 pixels around for the dotted frame and the label shadow */
	parent()->damage(FL_DAMAGE_ALL, X1 - 2, y() - 2, X2 - X1 + 4, Y2 - y() + 4);
}

/* two sheets sticking out behind a bin drawn at x, y with size w (not all themes show them):
 * drawn first, the bin goes on top */
static void draw_papers(int x, int y, int w) {
	const double u = w / 48.0;
	const double sheets[2][8] = {
		{ 8, -3, 22, -9, 31, 13, 17, 19},
		{24, -7, 40, -3, 35, 20, 19, 16},
	};

	for(const auto &p : sheets) {
		fl_color(FL_WHITE);
		fl_begin_polygon();
		for(int i = 0; i < 8; i += 2) fl_vertex(x + p[i] * u, y + p[i + 1] * u);
		fl_end_polygon();

		fl_color(FL_DARK3);
		fl_begin_loop();
		for(int i = 0; i < 8; i += 2) fl_vertex(x + p[i] * u, y + p[i + 1] * u);
		fl_end_loop();
	}
}

void DesktopIcon::draw(void) {
	if(image() && (damage() & FL_DAMAGE_ALL)) {
		Fl_Image *im = image();

		/* center image in the box */
		int ix = (w()/2) - (im->w()/2);
		int iy = (h()/2) - (im->h()/2);
		ix += x();
		iy += y();

		if(papers)
			draw_papers(ix, iy, im->w());

		if(is_focused()) {
			/* create darker image only when needed */
			if(!darker_img) {
				/*
				 * Copy the pixels, not the Fl_Shared_Image: its copy() is another reference
				 * to the cached image (to be released, not deleted, and darkening it would
				 * darken every icon using it).
				 */
				const Fl_Image *src = im;
				Fl_Shared_Image *shared = im->as_shared_image();
				if(shared && shared->image()) src = shared->image();
				darker_img.reset(src->copy(src->w(), src->h()));
				darker_img->color_average(FL_BLUE, 0.6);
			}

			darker_img->draw(ix, iy);
		} else {
			im->draw(ix, iy);
		}
	}
	
	/* while it is being renamed, the field stands in place of the label */
	bool renaming = ((Desktop*)parent())->renaming_icon() == this;

	if(opts && opts->label_visible && !renaming && (damage() & (FL_DAMAGE_ALL | EDE_DESKTOP_DAMAGE_CHILD_LABEL))) {
		int X = x() + w()-(w()/2)-(lwidth/2);
		int Y = y() + h() + LABEL_OFFSET;

		Fl_Color old = fl_color();

		if(!opts->label_transparent) {
			fl_color(opts->label_background);
			fl_rectf(X, Y, lwidth, lheight);
		}

		int old_font = fl_font();
		int old_font_sz = fl_size();

		/* draw with icon's font */
		fl_font(labelfont(), labelsize());
		
		/* pseudo-shadow */
		fl_color(FL_BLACK);
		fl_draw(label(), X+1, Y+1, lwidth, lheight, align(), 0, 0);

		fl_color(opts->label_foreground);
		fl_draw(label(), X, Y, lwidth, lheight, align(), 0, 0);

		/* restore old font */
		fl_font(old_font, old_font_sz);

		if(is_focused()) {
			/* draw focused box on our way so later this can be used to draw customised boxes */
			fl_color(opts->label_foreground);
			fl_line_style(FL_DOT);

			fl_push_matrix();
			fl_begin_loop();
				fl_vertex(X, Y);
				fl_vertex(X + lwidth, Y);
				fl_vertex(X + lwidth, Y + lheight);
				fl_vertex(X, Y + lheight);
				fl_vertex(X, Y);
			fl_end_loop();
			fl_pop_matrix();

			/* revert to default line style */
			fl_line_style(0);
		}

		/* revert to old color whatever that be */
		fl_color(old);
	}
}

void DesktopIcon::open_target(void) {
	if(path.empty()) return;
	/* a file opens with the program of its type; ede-launch would try to run it.
	 * Quoted: a name with spaces ("new folder") was split into two arguments */
	run_async(icon_type == DESKTOP_ICON_TYPE_FILE ? "ede-files --open %s" : "ede-launch %s",
	          shell_quote(path.c_str()).c_str());
}

void DesktopIcon::popup_menu(int X, int Y) {
	/*
	 * init icon specific menu only when needed
	 * TODO: since menu for all icons is mostly the same, it can be shared; Desktop can
	 * have menu instance seeded to all icons
	 */
	if(!imenu) {
		imenu.reset(new Fl_Menu_Button(0, 0, 0, 0));
		imenu->menu(icon_type == DESKTOP_ICON_TYPE_HOME  ? home_menu :
		            icon_type == DESKTOP_ICON_TYPE_TRASH ? trash_menu : icon_menu);
	}

	/*
	 * Fl_Menu_Item::popup() by default does not call callbacks. The button is in the
	 * desktop while the menu is open, so FLTK attaches the menu to the desktop
	 * surface and not to an open dialog (the window focused last).
	 */
	/* only launchers (.desktop files) have something to edit */
	if(icon_type == DESKTOP_ICON_TYPE_NORMAL) icon_menu[MENU_EDIT].activate();
	else icon_menu[MENU_EDIT].deactivate();
	if(trash_has_items()) trash_menu[1].activate();
	else trash_menu[1].deactivate();

	Fl_Group *desk = parent();
	if(desk) desk->add(imenu.get());
	const Fl_Menu_Item *m = imenu->menu()->popup(X, Y, 0, 0, imenu.get());
	if(desk) desk->remove(imenu.get());

	/* call menu callbacks, passing correct parameters */
	if(m && m->callback())
		m->do_callback(0, this);
}

int DesktopIcon::handle(int event) {
	switch(event) {
		case FL_FOCUS:
		case FL_UNFOCUS:
		case FL_ENTER:
		case FL_LEAVE:
		/* We have to handle FL_MOVE too, if want to get only once FL_ENTER when entered or FL_LEAVE when leaved */
		case FL_MOVE:
			return 1;

		case FL_PUSH:
			if(Fl::event_button() == 3)
				popup_menu(Fl::event_x(), Fl::event_y());
			return 1;

		case FL_RELEASE: {
			/*
			 * Double click opens; with "Engage with just one click", a plain click does (not
			 * after dragging the icon, which is not a click, nor with Shift, which selects).
			 */
			if(Fl::event_button() != 1 || path.empty()) return 1;
			bool shift = Fl::event_state(FL_SHIFT) != 0;
			bool open = (opts && opts->one_click_exec) ? (Fl::event_is_click() && !shift)
			                                           : Fl::event_clicks() > 0;
			if(open) {
				/* the second click of a double click must not open it twice */
				Fl::event_clicks(0);
				open_target();
			}
			return 1;
		}

		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
			return 1;

		case FL_DND_RELEASE:
			E_DEBUG(E_STRLOC ": FL_DND_RELEASE on icon\n");
			return 1;
		case FL_PASTE:
			E_DEBUG(E_STRLOC ": FL_PASTE on icon with %s\n", Fl::event_text());
			return 1;
		default:
			break;
	}

	return 0;
}
