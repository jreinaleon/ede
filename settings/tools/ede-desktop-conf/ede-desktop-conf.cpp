// SPDX-FileCopyrightText: 2007-2008 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Desktop configuration tool
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2007-2008 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
#include <memory>
#include <edelib/Nls.h>
#include <config.h>
#endif

#include <unistd.h>
#include <string.h>

#include <FL/Fl.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Value_Slider.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Tiled_Image.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_ask.H>
#include <vector>
#include <FL/platform.H>

#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/Db.h>
#include <edelib/Resource.h>
#include <edelib/Debug.h>
#include <edelib/Util.h>
#include <edelib/FontFind.h>
#include <edelib/ForeignCallback.h>
#include <edelib/Ede.h>
#include <edelib/SingleInstance.h>


Fl_Menu_Item mode_menu[] = {
	{N_("Center"), 0, 0},
	{N_("Stretch"), 0, 0},
	{N_("Tile"), 0, 0},
	{0}
};

// make sure this part matches array positions in mode_menu[]
#define IMG_CENTER  0
#define IMG_STRETCH 1
#define IMG_TILE    2

Fl_Button*       browse;
Fl_Button*       desk_background_color;
Fl_Input*        desk_background;
Fl_Choice*       desk_background_mode;
Fl_Check_Button* desk_use_wallpaper;

Fl_Box*          wallpaper;
Fl_Box*          wallpaper_img;

Fl_Button*       icon_background_color;
Fl_Button*       icon_label_color;
Fl_Check_Button* icon_show_background_color;
Fl_Check_Button* icon_show_label;

int              icon_font;
int              icon_font_size;
Fl_Value_Slider* icon_label_width;
Fl_Input*        icon_font_txt;

Fl_Check_Button* engage_with_one_click;
static Fl_Check_Button* icon_show_home;
static Fl_Check_Button* icon_show_trash;

void set_wallpaper(const char* path) {
	if(!path)
		return;

	// fill input if not given
	const char* old = desk_background->value();
	if(!old || strcmp(old, path) != 0)
		desk_background->value(path);

	Fl_Image* img = Fl_Shared_Image::get(path);
	if(!img)
		return;

	int area_x = wallpaper->x() + 2;
	int area_y = wallpaper->y() + 2;
	int area_w = wallpaper->w() - 4;
	int area_h = wallpaper->h() - 4;

	/*
	 * Before doing anything with the image, first scale it relative to wallpaper box,
	 * which is relative to the screen sizes.
	 */
	int display_w = Fl::w();
	int display_h = Fl::h();
	int scale_w_factor, scale_h_factor;

	if(display_w > area_w)
		scale_w_factor = display_w / area_w;
	else
		scale_w_factor = 1;

	if(display_h > area_h)
		scale_h_factor = display_h / area_h;
	else
		scale_h_factor = 1;

	Fl_Image* rel_img = img->copy(img->w() / scale_w_factor, img->h() / scale_h_factor);

	/*
	 * Now all transformations will be applied on relative image
	 */
	int img_w = rel_img->w();
	int img_h = rel_img->h();

	wallpaper_img->position(area_x, area_y);

	switch(desk_background_mode->value()) {
		case IMG_STRETCH: {
			Fl_Image* transformed = rel_img->copy(area_w, area_h);
			wallpaper_img->size(area_w, area_h);
			wallpaper_img->image(transformed);
			break;
		}

		case IMG_TILE: {
			Fl_Tiled_Image* tiled = new Fl_Tiled_Image(rel_img, area_w, area_h);
			wallpaper_img->size(area_w, area_h);
			wallpaper_img->image(tiled);
			break;
		}

		case IMG_CENTER:
		default: // fallback
			if(img_w > wallpaper->w() && img_h > wallpaper->h()) {
				wallpaper_img->size(area_w, area_h);
				wallpaper_img->image(rel_img);
			} else {
				int pos_x = wallpaper_img->x();
				int pos_y = wallpaper_img->y();

				if(rel_img->w() < area_w)
					pos_x = pos_x + (area_w / 2) - (rel_img->w() / 2);
					
				if(rel_img->h() < area_h)
					pos_y = pos_y + (area_h / 2) - (rel_img->h() / 2);

				wallpaper_img->position(pos_x, pos_y);

				int sw = (rel_img->w() > area_w) ? area_w : rel_img->w();
				int sh = (rel_img->h() > area_h) ? area_h : rel_img->h();

				wallpaper_img->size(sw, sh);
				wallpaper_img->image(rel_img);
			}

			break;
	}
}

void disable_wallpaper(bool doit) {
	if(doit) {
		desk_use_wallpaper->value(0);
		desk_background_mode->deactivate();
		desk_background->deactivate();
		wallpaper->color(desk_background_color->color());
		browse->deactivate();
		// hide image
		wallpaper_img->hide();
	} else {
		desk_use_wallpaper->value(1);
		desk_background_mode->activate();
		desk_background->activate();
		browse->activate();
		wallpaper_img->show();

		if(!wallpaper_img->image())
			set_wallpaper(desk_background->value());
	}

	wallpaper->redraw();
}

void set_rgb_color(Fl_Button* btn, unsigned char r, unsigned char g, unsigned char b) {
	Fl_Color c = fl_rgb_color(r, g, b);
	btn->color(c);
}

void close_cb(Fl_Widget*, void* w) {
	edelib::Window* win = (edelib::Window*)w;
	win->hide();
}

void color_cb(Fl_Widget* btn, void*) {
	unsigned char r, g, b;

	Fl::get_color(btn->color(), r, g, b);

	if(fl_color_chooser(_("Choose color"), r, g, b)) {
		btn->color(fl_rgb_color(r, g, b));
		btn->redraw();
	}
}

void wallpaper_color_cb(Fl_Widget*, void* w) {
	unsigned char r, g, b;

	Fl::get_color(desk_background_color->color(), r, g, b);

	if(fl_color_chooser(_("Choose color"), r, g, b)) {
		Fl_Color c = fl_rgb_color(r, g, b);
		desk_background_color->color(c);
		desk_background_color->redraw();
		wallpaper->color(c);
		wallpaper_img->redraw();
		wallpaper->redraw();
	}
}

void browse_cb(Fl_Widget*, void*) {
	char* ret = fl_file_chooser(_("Background image"), "*.jpg\t*.png", desk_background->value());
	if(!ret)
		return;

	set_wallpaper(ret);
	wallpaper_img->redraw();
	wallpaper->redraw();
}

void wallpaper_use_cb(Fl_Widget*, void*) {
	if(desk_use_wallpaper->value()) {
		disable_wallpaper(false);
		set_wallpaper(desk_background->value());
	} else
		disable_wallpaper(true);
}

void choice_cb(Fl_Widget*, void*) {
	set_wallpaper(desk_background->value());
	wallpaper_img->redraw();
	wallpaper->redraw();
}

void apply_cb(Fl_Widget*, void* w) {
	edelib::Db db;
	if(!db.open_default(true)) {
		E_WARNING(_("%s: Unable to save the settings: %s\n"), E_STRLOC, db.error().c_str());
		return;
	}

	bool ok = true;
	auto put = [&](const char *key, long v) { ok = db.set(key, std::to_string(v)) && ok; };

	put("desktop.color", (long)desk_background_color->color());
	put("desktop.wallpaper_use", desk_use_wallpaper->value());
	put("desktop.wallpaper_mode", desk_background_mode->value());

	if(desk_background->value())
		ok = db.set("desktop.wallpaper", desk_background->value()) && ok;

	put("icons.label_background", (long)icon_background_color->color());
	put("icons.label_foreground", (long)icon_label_color->color());
	/*
	 * By name ("face size"), as ede-desktop reads it: a font number is only valid in the
	 * process that listed the fonts.
	 */
	const char *font_name = Fl::get_font_name((Fl_Font)icon_font, 0);
	if(font_name) {
		char buf[128];
		snprintf(buf, sizeof(buf), "%s %i", font_name, icon_font_size);
		ok = db.set("icons.label_fontname", buf) && ok;
	}
	put("icons.label_maxwidth", icon_label_width->value());
	put("icons.label_transparent", !icon_show_background_color->value());
	put("icons.label_visible", icon_show_label->value());
	put("icons.one_click_exec", engage_with_one_click->value());
	put("icons.show_home", icon_show_home->value());
	put("icons.show_trash", icon_show_trash->value());

	if(ok)
		edelib::foreign_callback_call("ede-desktop");
	else
		E_WARNING(_("%s: Some settings were not saved: %s\n"), E_STRLOC, db.error().c_str());
}

void ok_cb(Fl_Widget*, void* w) {
	edelib::Window* win = (edelib::Window*)w;
	apply_cb(0, win);
	/* a hack so ede-desktop-conf can send a message before it was closed */
	usleep(120000); 
	win->hide();
}

/* the font as "face size", so the size chosen is visible too */
static void show_font(void) {
	char buf[128];
	const char *name = Fl::get_font_name((Fl_Font)icon_font, 0);
	snprintf(buf, sizeof(buf), "%s %i", name ? name : "", icon_font_size);
	icon_font_txt->value(buf);
}

/*
 * A list of the installed fonts, each line drawn in its own font, and the size. Returns false
 * when the dialog was cancelled.
 */
static bool choose_font(int &font, int &size) {
	static int count = Fl::set_fonts("-*");

	const auto win = std::make_unique<Fl_Double_Window>(340, 380, _("Choose font"));
	Fl_Hold_Browser *list = new Fl_Hold_Browser(10, 10, 320, 280);
	Fl_Spinner *sz = new Fl_Spinner(80, 300, 70, 25, _("Size:"));
	Fl_Return_Button *ok = new Fl_Return_Button(160, 340, 80, 28, fl_ok);
	Fl_Button *cancel = new Fl_Button(250, 340, 80, 28, fl_cancel);
	win->end();
	win->set_modal();

	sz->type(FL_INT_INPUT);
	sz->range(4, 96);
	sz->value(size);

	/* the plain face of every font; the line number is the FLTK font number + 1 */
	std::vector<int> index;
	for(int i = 0; i < count; i++) {
		int attr = 0;
		const char *name = Fl::get_font_name((Fl_Font)i, &attr);
		if(!name || attr != 0) continue;

		char line[256];
		snprintf(line, sizeof(line), "@F%i@.%s", i, name);
		list->add(line);
		index.push_back(i);
		if(i == font) list->value((int)index.size());
	}

	/* flags[0]: the dialog is over; flags[1]: it was closed with OK */
	bool flags[2] = { false, false };
	ok->callback([](Fl_Widget*, void *d) { ((bool*)d)[0] = true; ((bool*)d)[1] = true; }, flags);
	cancel->callback([](Fl_Widget*, void *d) { ((bool*)d)[0] = true; }, flags);
	win->callback([](Fl_Widget*, void *d) { ((bool*)d)[0] = true; }, flags);

	win->show();
	while(win->shown() && !flags[0])
		Fl::wait();

	int sel = list->value();
	bool accepted = flags[1] && sel > 0;
	if(accepted) {
		font = index[sel - 1];
		size = (int)sz->value();
	}

	win->hide();
	return accepted;
}

void browse_fonts_cb(Fl_Widget*, void*) {
	int font = icon_font, size = icon_font_size;
	if(!choose_font(font, size))
		return;

	icon_font = font;
	icon_font_size = size;
	show_font();
}

void load_settings(void) {
	/* the defaults are in the package database (ede-core/data/defaults.sql) */
	edelib::Db db;
	if(!db.open_default())
		E_WARNING(_("%s: Unable to read the settings: %s\n"), E_STRLOC, db.error().c_str());

	int d_background_color = (int)db.get_long("desktop.color", 0);
	int b_mode = (int)db.get_long("desktop.wallpaper_mode", 0);
	bool d_wp_use = db.get_long("desktop.wallpaper_use", 0) != 0;
	std::string wpath = db.get("desktop.wallpaper", "");
	/* a bare name is one of the installed wallpapers */
	if(!wpath.empty() && wpath[0] != '/')
		wpath = edelib::Resource::find_data(("wallpapers/" + wpath).c_str(), edelib::RES_USER_FIRST, nullptr);
	bool wpath_found = !wpath.empty();

	int i_background_color = (int)db.get_long("icons.label_background", 0);
	int i_label_color = (int)db.get_long("icons.label_foreground", 0);
	int i_show_background_color = (int)db.get_long("icons.label_transparent", 0);
	int i_show_label = (int)db.get_long("icons.label_visible", 0);
	int i_label_width = (int)db.get_long("icons.label_maxwidth", 0);
	bool one_click = db.get_long("icons.one_click_exec", 0) != 0;

	/* as ede-desktop when nothing is set */
	icon_font = FL_HELVETICA;
	icon_font_size = 12;

	std::string fname = db.get("icons.label_fontname", "");
	Fl_Font f;
	if(!fname.empty() && edelib::font_find(fname.c_str(), f, icon_font_size))
		icon_font = f;

	desk_background_color->color(d_background_color);
	wallpaper->color(d_background_color);
	desk_background_mode->value(b_mode);
	desk_use_wallpaper->value(d_wp_use);

	if(d_wp_use && wpath_found)
		set_wallpaper(wpath.c_str());
	else
		disable_wallpaper(true);

	icon_background_color->color(i_background_color);
	icon_label_color->color(i_label_color);
	icon_show_background_color->value(!i_show_background_color);
	icon_show_label->value(i_show_label);
	icon_label_width->value(i_label_width);
	engage_with_one_click->value(one_click);
	icon_show_home->value(db.get_long("icons.show_home", 1) != 0);
	icon_show_trash->value(db.get_long("icons.show_trash", 1) != 0);

	show_font();
}

/* tab asked for on the command line: 1 background, 2 icons, 3 icons behaviour, 4 system icons; 0 if none */
static int group_from_args(int argc, const char *const *argv) {
	if(argc < 1) return 0;
	if(strcmp(argv[0], "--desktop") == 0)         return 1;
	if(strcmp(argv[0], "--icons") == 0)           return 2;
	if(strcmp(argv[0], "--icons-behaviour") == 0) return 3;
	if(strcmp(argv[0], "--system-icons") == 0)    return 4;
	return 0;
}

static Fl_Tabs  *tabs;
static Fl_Group *groups[4];

/*
 * another start while open: show the tab it asked for. Without an argument (Background on
 * the desktop menu) that is Background, as when the dialog starts.
 */
static void another_instance_cb(int argc, const char *const *argv, void*) {
	int g = group_from_args(argc, argv);
	if(g == 0) g = 1;
	tabs->value(groups[g - 1]);
}

int main(int argc, char** argv) {
	EDE_APPLICATION("ede-desktop-conf");

	/* one dialog at a time; a later start raises this one and selects its tab here */
	if(!edelib::single_instance("ede-desktop-conf", argc, argv))
		return 0;

	int show_group = group_from_args(argc - 1, argv + 1);
	if(show_group == 0) show_group = 1;

	edelib::Window* win = new edelib::Window(550, 285, _("Desktop options"), edelib::WIN_INIT_IMAGES);
	win->begin();
		tabs = new Fl_Tabs(10, 10, 530, 230);
		tabs->begin();

			Fl_Group* g1 = new Fl_Group(20, 30, 510, 200, _("Background"));
			if(show_group != 1)
				g1->hide();

			g1->begin();
			/*
				Fl_Box* b1 = new Fl_Box(85, 196, 100, 15);
				b1->box(FL_BORDER_BOX);

				Fl_Box* b2 = new Fl_Box(30, 43, 210, 158);
				b2->box(FL_THIN_UP_BOX);
				*/

				/* box size is intentionaly odd so preserve aspect ratio */
				wallpaper = new Fl_Box(43, 53, 184, 138);
				wallpaper->box(FL_DOWN_BOX);
				wallpaper->color(FL_BLACK);

				/* 
				 * Real image, since box will be resized as image size, but not
				 * larger than wallpaper box. wallpaper_img will be resized in set_wallpaper()
				 */
				wallpaper_img = new Fl_Box(wallpaper->x(), wallpaper->y(), 0, 0);
				wallpaper_img->box(FL_NO_BOX);
				wallpaper_img->align(FL_ALIGN_CLIP);

				/*
				Fl_Box* b4 = new Fl_Box(60, 206, 145, 14);
				b4->box(FL_THIN_UP_BOX);
				*/

				desk_background = new Fl_Input(295, 80, 190, 25, _("Image:"));

				browse = new Fl_Button(490, 80, 25, 25, "...");
				browse->callback(browse_cb);

				desk_background_mode = new Fl_Choice(295, 116, 220, 24, _("Mode:"));
				desk_background_mode->down_box(FL_BORDER_BOX);
				ede_translate_menu(mode_menu);
				desk_background_mode->menu(mode_menu);
				desk_background_mode->callback(choice_cb);

				desk_background_color = new Fl_Button(295, 161, 25, 24, _("Background color"));
				desk_background_color->color(FL_BLACK);
				desk_background_color->align(FL_ALIGN_RIGHT);
				desk_background_color->callback(wallpaper_color_cb);

				desk_use_wallpaper = new Fl_Check_Button(295, 45, 220, 25, _("Use wallpaper"));
				desk_use_wallpaper->down_box(FL_DOWN_BOX);
				desk_use_wallpaper->value(1);
				desk_use_wallpaper->callback(wallpaper_use_cb);
			g1->end();

			Fl_Group* g2 = new Fl_Group(20, 30, 510, 195, _("Icons"));
			if(show_group != 2)
				g2->hide();

			g2->begin();
				icon_background_color = new Fl_Button(30, 51, 25, 24, _("Background color"));
				icon_background_color->color(FL_BLUE);
				icon_background_color->align(FL_ALIGN_RIGHT);
				icon_background_color->callback((Fl_Callback*)color_cb);

				icon_label_color = new Fl_Button(30, 91, 25, 24, _("Label color"));
				icon_label_color->color(FL_WHITE);
				icon_label_color->align(FL_ALIGN_RIGHT);
				icon_label_color->callback((Fl_Callback*)color_cb);

				icon_show_background_color = new Fl_Check_Button(260, 50, 220, 25, _("Show background color"));
				icon_show_background_color->down_box(FL_DOWN_BOX);

				icon_show_label = new Fl_Check_Button(260, 90, 220, 25, _("Show label"));
				icon_show_label->down_box(FL_DOWN_BOX);

				icon_label_width = new Fl_Value_Slider(30, 155, 220, 25, _("Label width"));
				icon_label_width->type(5);
				icon_label_width->step(1);
				icon_label_width->maximum(200);
				icon_label_width->align(FL_ALIGN_TOP_LEFT);

				icon_font_txt = new Fl_Input(260, 155, 190, 25, _("Label font"));
				icon_font_txt->align(FL_ALIGN_TOP_LEFT);

				Fl_Button* icon_font_browse_button = new Fl_Button(455, 155, 25, 25, "...");
				icon_font_browse_button->callback(browse_fonts_cb, icon_font_txt);

			g2->end();

			Fl_Group* g3 = new Fl_Group(20, 30, 510, 195, _("Icons behaviour"));
			if(show_group != 3)
				g3->hide();

			g3->begin();
				engage_with_one_click = new Fl_Check_Button(30, 50, 220, 25, _("Engage with just one click"));
				engage_with_one_click->down_box(FL_DOWN_BOX);
			g3->end();

			Fl_Group* g4 = new Fl_Group(20, 30, 510, 195, _("System icons"));
			if(show_group != 4)
				g4->hide();

			g4->begin();
				icon_show_home = new Fl_Check_Button(30, 50, 220, 25, _("Show the home folder"));
				icon_show_home->down_box(FL_DOWN_BOX);

				icon_show_trash = new Fl_Check_Button(30, 85, 220, 25, _("Show the trash"));
				icon_show_trash->down_box(FL_DOWN_BOX);
			g4->end();
		tabs->end();
		groups[0] = g1;
		groups[1] = g2;
		groups[2] = g3;
		groups[3] = g4;

		/* Fl_Button* ok = new Fl_Button(260, 250, 90, 25, _("&OK"));
		ok->callback(ok_cb, win); */
		Fl_Button* ok = new Fl_Button(355, 250, 90, 25, _("&OK"));
		ok->callback(ok_cb, win);
		Fl_Button* cancel = new Fl_Button(450, 250, 90, 25, _("&Cancel"));
		cancel->callback(close_cb, win);
	win->end();
	load_settings();
	edelib::single_instance_callback(another_instance_cb);
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
