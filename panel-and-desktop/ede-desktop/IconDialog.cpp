// SPDX-FileCopyrightText: 2006-2014 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2006-2014 Sanel Zukan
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

#include <memory>
#include <ctype.h>
#include <limits.h>

#include <FL/Fl_Window.H>
#include <FL/platform.H>
#include <wayland-client.h>
#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Check_Button.H>

#include <edelib/Nls.h>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <edelib/DesktopFile.h>
#include <edelib/Debug.h>
#include <edelib/StrUtil.h>
#include <edelib/Util.h>
#include <edelib/MessageBox.h>
#include <edelib/IconLoader.h>
#include <edelib/SingleInstance.h>

#include "IconDialog.h"
#include "IconPicker.h"
#include "DesktopIcon.h"
#include "Desktop.h"
#include "Globals.h"

using std::string;
EDELIB_NS_USING_LIST(8, (dir_home,
						  build_filename,
						  alert,
						  ask,
						  ICON_SIZE_HUGE,
						  IconLoader,
						  DesktopFile,
						  DESK_FILE_TYPE_APPLICATION))

/*
 * Default icon of a new launcher: the freedesktop name first (Papirus and most themes have
 * it), then the one of the EDE theme. The first one found is used; if none is, the name
 * is saved anyway and the button says it can be clicked.
 */
static const char *default_icons[] = { "application-x-executable", "empty" };
#define DEFAULT_ICON default_icons[0]

/* it is safe to be globals */
static Fl_Window       *win;
static Fl_Button       *img, *browse, *ok, *cancel;
static Fl_Input        *name, *comment, *execute, *workdir;
static Fl_Choice       *icon_type;
static Fl_Check_Button *run_in_terminal, *start_notify;
static std::string          img_path, old_desktop_path;
static DesktopIcon     *curr_icon;

/* the only supported type for now is application */
static Fl_Menu_Item menu_items[] = {
	{N_("Application"), 0, 0, 0},
	{0}
};

static bool is_empty(const char *str) {
	if(!str) return true;
	const char *p = str;

	while(*p++) {
		if(!isspace(*p)) return false;
	}

	return true;
}

inline bool is_empty_input(Fl_Input *i) {
	return is_empty(i->value());
}

/* closing the dialog also closes the icon picker opened from it */
static void close_dialog(void) {
	icon_picker_hide();
	win->hide();
}

static void cancel_cb(Fl_Widget*, void*) {
	close_dialog();
}

static void ok_cb(Fl_Widget*, void *d) {
	if(is_empty_input(name) || is_empty_input(execute)) {
		/* do nothing */
		close_dialog();
		return;
	}
	
	Desktop *self = (Desktop*)d;
	
	DesktopFile df;
	df.create_new(DESK_FILE_TYPE_APPLICATION);
	df.set_name(name->value());

	if(comment->value())
		df.set_comment(comment->value());

	df.set_icon((img_path.length() > 1) ? img_path.c_str() : DEFAULT_ICON);
	df.set_exec(execute->value());
	
	if(!is_empty_input(workdir))
		df.set_path(workdir->value());
	
	df.set_startup_notify(start_notify->value());
	df.set_terminal(run_in_terminal->value());

	/* determine filename and save it */
	std::string file = name->value();
	for(char &c : file)
		c = (char)tolower((unsigned char)c);
	file += EDE_DESKTOP_DESKTOP_EXT;

	/* go through the file and replace spaces with '_' */
	for(std::string::size_type i = 0; i < file.length(); i++)
		if(isspace(file[i])) file[i] = '_';

	std::string path = build_filename(self->desktop_path(), file.c_str());
	
	int  X = 0, Y = 0;
	if(curr_icon) {
		X = curr_icon->wanted_x >= 0 ? curr_icon->wanted_x : curr_icon->x();
		Y = curr_icon->wanted_y >= 0 ? curr_icon->wanted_y : curr_icon->y();
		/* try to remove icon from filesystem only when we can't overwrite old icon path */
		self->remove_icon(curr_icon, old_desktop_path != path);
	}

	if(df.save(path.c_str())) {
		DesktopIcon *ic = self->read_desktop_file(path.c_str(), file.c_str());
		if(ic) {
			if(X > 0 || Y > 0) {
				ic->position(X, Y);
				ic->wanted_x = X;
				ic->wanted_y = Y;
			}
			self->add(ic);
		}

		self->redraw();
		
		/* 
		 * In case when we rename icon, icon position will not be saved (because they are saved by icon basename). So
		 * with different paths we are assured the name was changed and we proceed further.
		 */
		if(old_desktop_path != path) self->save_icons_positions();
	} else {
		alert(_("Unable to create '%s' file. Received error is: %s\n"), path.c_str(), df.strerror());
	}

	close_dialog();
}

/* the picker is not modal: the desktop and this dialog keep running while it is open */
static void img_browse_cb(Fl_Widget*, void*) {
	icon_picker_show([](const std::string &icon) {
		if(icon.empty() || !win || !win->shown()) return;
		img_path = icon;
		if(IconLoader::set(img, img_path.c_str(), ICON_SIZE_HUGE)) img->label(NULL);
		img->redraw();
	});
}

static void file_browse_cb(Fl_Widget*, void*) {
	const char *p = fl_file_chooser(_("Choose program path to execute"), "*", 0, 0);
	if(p) execute->value(p);
}

static void dir_browse_cb(Fl_Widget*, void*) {
	const char *p = fl_dir_chooser(_("Choose directory"), "*", 0);
	if(p) workdir->value(p);
}

/*
 * Raise the open dialog, and the picker on top of it, once the desktop menu that asked for
 * it is gone. This runs while the menu is closing; if the compositor handled the activation
 * first, closing the menu gave the keyboard back to the desktop layer (seen in labwc 0.8.3).
 * The roundtrip on the FLTK connection makes sure labwc has destroyed the menu before the
 * activation request, which goes through another connection.
 */
static void raise_dialog_cb(void*) {
	if(!win || !win->shown()) return;
	wl_display_roundtrip(fl_wl_display());
	edelib::toplevel_raise(EDE_DESKTOP_APP, win->label());
	icon_picker_raise();
}

#define BUFSIZE PATH_MAX

bool icon_dialog_open(void) {
	return win && win->shown();
}

void icon_dialog_icon_edit(Desktop *self, DesktopIcon *d) {
	/*
	 * One dialog at a time, as the other EDE dialogs: if it is open, bring it (and the icon
	 * picker opened from it) to the front where it is, with what was typed.
	 */
	if(win && win->shown()) {
		Fl::remove_timeout(raise_dialog_cb);
		Fl::add_timeout(0.0, raise_dialog_cb);
		return;
	}

	/* titles as the menu entries that open the dialog */
	const char  *lbl = d ? _("Edit launcher") : _("Create launcher");
	std::unique_ptr<DesktopFile> df;
	char         buf[BUFSIZE];
	old_desktop_path = "";
	curr_icon        = d;
	
	if(d) {
		df = std::make_unique<DesktopFile>();
		if(!df->load(d->get_path())) {
			df.reset();

			int ret = ask(_("Unable to load .desktop file for this icon. Would you like to create a new icon instead?"));
			if(!ret) return;

			/* force NULL on icon, so we can run dialog in 'create' mode */
			d = NULL;
		}
		
		if(d) old_desktop_path = d->get_path();
	}

	/* the closed dialog of the last time */
	if(win) {
		icon_picker_hide();
		Fl::delete_widget(win);
		win = NULL;
	}
	
	win = new Fl_Window(450, 220, lbl);
	Fl_Tabs *tabs = new Fl_Tabs(10, 10, 430, 165);
	tabs->begin();
		Fl_Group *g1 = new Fl_Group(15, 30, 415, 140, _("Basic"));
		g1->begin();
			img = new Fl_Button(20, 45, 80, 75);
			img->callback(img_browse_cb);
			img->tooltip(_("Click to select icon"));
			
			if(d) {
				E_ASSERT(df != NULL);
				if(df->icon(buf, BUFSIZE)) {
					IconLoader::set(img, buf, ICON_SIZE_HUGE);
					img_path = buf;
				} 
			}

			/* handles even the case when we are creating the new icon */
			if(!img->image()) {
				img_path = DEFAULT_ICON;
				for(const char *ic : default_icons) {
					if(IconLoader::set(img, ic, ICON_SIZE_HUGE)) {
						img_path = ic;
						break;
					}
				}
			}
			if(!img->image()) img->label(_("Choose\nicon..."));
			
			name = new Fl_Input(210, 45, 215, 25, _("Name:"));
			if(d && df->name(buf, BUFSIZE)) name->value(buf);
			
			comment = new Fl_Input(210, 75, 215, 25, _("Comment:"));
			if(d && df->comment(buf, BUFSIZE)) comment->value(buf);
			
			execute = new Fl_Input(210, 105, 185, 25, _("Execute:"));
			if(d && df->exec(buf, BUFSIZE)) execute->value(buf);
			
			browse = new Fl_Button(400, 105, 25, 25, "...");
			browse->callback(file_browse_cb);
			
			icon_type = new Fl_Choice(210, 135, 215, 25, _("Type:"));
			icon_type->down_box(FL_BORDER_BOX);
			ede_translate_menu(menu_items);
			icon_type->menu(menu_items);
		g1->end();		   
		
		Fl_Group *g2 = new Fl_Group(15, 30, 420, 140, _("Details"));
		g2->hide();
		g2->begin();
			run_in_terminal = new Fl_Check_Button(195, 80, 235, 25, _("Run in terminal"));
			run_in_terminal->down_box(FL_DOWN_BOX);
			if(df) run_in_terminal->value(df->terminal());

			workdir = new Fl_Input(195, 45, 205, 25, _("Working directory:"));
			if(df && df->path(buf, BUFSIZE)) workdir->value(buf);

			Fl_Button *browsedir = new Fl_Button(405, 45, 25, 25, "...");
			browsedir->callback(dir_browse_cb);

			start_notify = new Fl_Check_Button(195, 110, 235, 25, _("Use startup notification"));
			start_notify->down_box(FL_DOWN_BOX);
			if(df) start_notify->value(df->startup_notify());
		g2->end();
	tabs->end();	

	/* Enter in a field confirms the dialog */
	ok = new Fl_Return_Button(255, 185, 90, 25, _("&OK"));
	ok->callback(ok_cb, self);
	cancel = new Fl_Button(350, 185, 90, 25, _("&Cancel"));
	cancel->callback(cancel_cb);

	win->end();
	win->callback(cancel_cb);
	/* fixed size: maximizing would only add empty space (doc 06, point 2) */
	win->size_range(win->w(), win->h(), win->w(), win->h());
	/*
	 * Not modal: a modal window takes the input of the desktop surface, and of the icon
	 * picker, which needs input while this dialog is open. It still stays above the desktop.
	 */
	win->set_non_modal();
	
	Fl::focus(name);
	win->show();
}
