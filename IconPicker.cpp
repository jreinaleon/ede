// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Icon picker for the launcher dialog
 * Copyright (C) 2026 Jose Reina Leon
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
 */

/*
 * Why not edelib::icon_chooser(): it decodes every icon of the size before showing its
 * window, inside a modal loop of the desktop process. With Papirus that is some 19000 SVG
 * files at 64x64, so the desktop hangs for minutes and every decoded image stays in the
 * shared image cache. Here the theme is only listed (file names), and an image is decoded
 * when its cell becomes visible, from an idle callback that stops after a few milliseconds,
 * scaled to the cell size; the full-size image is released at once.
 */

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include <edelib/IconLoader.h>
#include <edelib/IconTheme.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <list>
#include <memory>
#include <string>
#include <vector>

#include "IconPicker.h"

EDELIB_NS_USING_LIST(3, (IconLoader, IconTheme, ICON_SIZE_HUGE))

namespace {

/* size of the icons listed (the one the launcher shows) and of their cells in the grid */
constexpr int ICON_PX = 48;
constexpr int CELL_W  = 92;
constexpr int CELL_H  = ICON_PX + 34;
constexpr int SB_W    = 16;
/* time an idle call may spend decoding icons, so input and redraws are not delayed */
constexpr auto LOAD_SLICE = std::chrono::milliseconds(15);

/*
 * Categories, from the name of the directory that holds the icon (apps, places...): the
 * Context key of index.theme is not exposed by IconTheme and its values vary by theme.
 */
enum Category { CAT_ALL, CAT_APPS, CAT_CATEGORIES, CAT_PLACES, CAT_DEVICES, CAT_MIMETYPES,
                CAT_ACTIONS, CAT_STATUS, CAT_EMBLEMS, CAT_OTHER };

const char *category_label(int c) {
	switch(c) {
		case CAT_ALL:        return _("All icons");
		case CAT_APPS:       return _("Applications");
		case CAT_CATEGORIES: return _("Menu categories");
		case CAT_PLACES:     return _("Places");
		case CAT_DEVICES:    return _("Devices");
		case CAT_MIMETYPES:  return _("File types");
		case CAT_ACTIONS:    return _("Actions");
		case CAT_STATUS:     return _("Status");
		case CAT_EMBLEMS:    return _("Emblems");
		default:             return _("Other");
	}
}

Category category_of_dir(const std::string &dir) {
	if(dir == "apps" || dir == "applications") return CAT_APPS;
	if(dir == "categories")                    return CAT_CATEGORIES;
	if(dir == "places")                        return CAT_PLACES;
	if(dir == "devices")                       return CAT_DEVICES;
	if(dir == "mimetypes" || dir == "mimes")   return CAT_MIMETYPES;
	if(dir == "actions")                       return CAT_ACTIONS;
	if(dir == "status")                        return CAT_STATUS;
	if(dir == "emblems")                       return CAT_EMBLEMS;
	return CAT_OTHER;
}

struct IconEntry {
	std::string name;      /* theme name: file name without extension */
	std::string lname;     /* lower case, for the search */
	std::string path;
	Category    category;
	std::string label;     /* name shortened to the cell width, made when first drawn */
	std::unique_ptr<Fl_Image> img;
	bool        tried = false;

	/* decode the file and keep a copy scaled to ICON_PX; the shared image is released */
	void load(void) {
		tried = true;
		Fl_Shared_Image *si = Fl_Shared_Image::get(path.c_str());
		if(!si) return;

		const Fl_Image *src = si->image();
		if(src && si->w() > 0 && si->h() > 0) {
			int W = ICON_PX, H = ICON_PX;
			if(si->w() > si->h())
				H = std::max(1, si->h() * ICON_PX / si->w());
			else if(si->h() > si->w())
				W = std::max(1, si->w() * ICON_PX / si->h());
			img.reset(src->copy(W, H));
		}
		si->release();
	}
};

/* the name cut to 'width' pixels with an ellipsis, on UTF-8 character boundaries */
std::string fit_label(const std::string &s, int width) {
	if(fl_width(s.c_str()) <= width) return s;

	static const char ellipsis[] = "\xe2\x80\xa6";
	std::string out = s;
	while(!out.empty()) {
		const char *b = out.c_str();
		const char *prev = fl_utf8back(b + out.size() - 1, b, b + out.size());
		out.erase(prev - b);
		if(fl_width((out + ellipsis).c_str()) <= width) break;
	}
	return out + ellipsis;
}

/* Grid of icons with a vertical scrollbar; draws and decodes only the visible cells. */
class IconGrid : public Fl_Group {
	Fl_Scrollbar *sb;
	std::vector<IconEntry*> items;
	int sel = -1;

	int ix(void) const { return x() + Fl::box_dx(box()); }
	int iy(void) const { return y() + Fl::box_dy(box()); }
	int iw(void) const { return w() - Fl::box_dw(box()) - SB_W; }
	int ih(void) const { return h() - Fl::box_dh(box()); }
	int cols(void) const { return std::max(1, iw() / CELL_W); }
	int pad(void) const { return (iw() - cols() * CELL_W) / 2; }
	int pos(void) const { return sb->value(); }

	/* range of item indexes at least partly visible: [first, last) */
	void visible_range(int &first, int &last) const {
		first = (pos() / CELL_H) * cols();
		last  = std::min<int>(items.size(), ((pos() + ih() - 1) / CELL_H + 1) * cols());
	}

	int item_at(int ex, int ey) const {
		int cx = ex - ix() - pad(), cy = ey - iy() + pos();
		if(cx < 0 || cy < 0 || cx >= cols() * CELL_W) return -1;
		int idx = (cy / CELL_H) * cols() + cx / CELL_W;
		return idx < (int)items.size() ? idx : -1;
	}

	static void scroll_cb(Fl_Widget*, void *d) { ((IconGrid*)d)->redraw(); }

	static void load_idle(void *d) {
		if(!((IconGrid*)d)->load_some())
			Fl::remove_idle(load_idle, d);
	}

	/* decode visible icons for one time slice; true if some are left */
	bool load_some(void) {
		int first, last;
		visible_range(first, last);

		auto start = std::chrono::steady_clock::now();
		bool loaded = false, more = false;

		for(int i = first; i < last; i++) {
			if(items[i]->tried) continue;
			if(loaded && std::chrono::steady_clock::now() - start > LOAD_SLICE) {
				more = true;
				break;
			}
			items[i]->load();
			loaded = true;
		}

		if(loaded) redraw();
		return more;
	}

	int total_h(void) const {
		int rows = ((int)items.size() + cols() - 1) / cols();
		return std::max(rows * CELL_H, ih());
	}

	void scroll_to(int p) {
		sb->value(std::clamp(p, 0, total_h() - ih()), ih(), 0, total_h());
	}

	void update_scrollbar(void) { scroll_to(pos()); }

public:
	std::function<void(void)> on_select;

	IconGrid(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
		box(FL_DOWN_BOX);
		color(FL_BACKGROUND2_COLOR);
		selection_color(FL_SELECTION_COLOR);
		sb = new Fl_Scrollbar(X + W - Fl::box_dx(box()) - SB_W, Y + Fl::box_dy(box()),
		                      SB_W, H - Fl::box_dh(box()));
		sb->linesize(CELL_H);
		sb->callback(scroll_cb, this);
		end();
		resizable(nullptr);
		update_scrollbar();
	}

	~IconGrid() { Fl::remove_idle(load_idle, this); }

	void set_items(std::vector<IconEntry*> v, const std::string &keep) {
		items = std::move(v);
		sel = -1;
		for(size_t i = 0; i < items.size() && !keep.empty(); i++)
			if(items[i]->name == keep) { sel = (int)i; break; }

		scroll_to(0);
		if(sel >= 0) show_item(sel);
		redraw();
		if(on_select) on_select();
	}

	const IconEntry *selected(void) const { return sel >= 0 ? items[sel] : nullptr; }

	void select(int idx) {
		if(items.empty()) return;
		sel = std::clamp(idx, 0, (int)items.size() - 1);
		show_item(sel);
		redraw();
		if(on_select) on_select();
	}

	/* scroll so the item is fully visible */
	void show_item(int idx) {
		int top = (idx / cols()) * CELL_H, p = pos();
		if(top < p)
			p = top;
		else if(top + CELL_H > p + ih())
			p = top + CELL_H - ih();
		scroll_to(p);
	}

	void resize(int X, int Y, int W, int H) FL_OVERRIDE {
		Fl_Widget::resize(X, Y, W, H);
		sb->resize(X + W - Fl::box_dx(box()) - SB_W, Y + Fl::box_dy(box()), SB_W, H - Fl::box_dh(box()));
		update_scrollbar();
	}

	void draw(void) FL_OVERRIDE {
		draw_box();
		fl_push_clip(ix(), iy(), iw(), ih());

		int first, last;
		visible_range(first, last);
		bool pending = false;

		fl_font(FL_HELVETICA, 11);
		for(int i = first; i < last; i++) {
			IconEntry *e = items[i];
			int cx = ix() + pad() + (i % cols()) * CELL_W;
			int cy = iy() + (i / cols()) * CELL_H - pos();

			Fl_Color fg = labelcolor();
			if(i == sel) {
				Fl_Color bg = Fl::focus() == this ? selection_color() : fl_color_average(selection_color(), color(), 0.4f);
				fl_color(bg);
				fl_rectf(cx + 2, cy + 2, CELL_W - 4, CELL_H - 4);
				fg = fl_contrast(fg, bg);
			}

			if(e->img)
				e->img->draw(cx + (CELL_W - e->img->w()) / 2, cy + 6 + (ICON_PX - e->img->h()) / 2);
			else if(!e->tried)
				pending = true;

			if(e->label.empty()) e->label = fit_label(e->name, CELL_W - 8);
			fl_color(fg);
			fl_draw(e->label.c_str(), cx + 4, cy + ICON_PX + 10, CELL_W - 8, CELL_H - ICON_PX - 12,
			        FL_ALIGN_TOP | FL_ALIGN_CLIP);
		}

		if(items.empty()) {
			fl_color(fl_inactive(labelcolor()));
			fl_draw(_("No icons"), ix(), iy(), iw(), ih(), FL_ALIGN_CENTER);
		}

		fl_pop_clip();
		draw_child(*sb);

		if(pending && !Fl::has_idle(load_idle, this))
			Fl::add_idle(load_idle, this);
	}

	int handle(int event) FL_OVERRIDE {
		switch(event) {
			case FL_PUSH: {
				if(Fl::event_inside(sb)) return Fl_Group::handle(event);
				if(Fl::focus() != this) { Fl::focus(this); redraw(); }
				int idx = item_at(Fl::event_x(), Fl::event_y());
				if(idx >= 0) {
					select(idx);
					if(Fl::event_clicks()) do_callback();
				}
				return 1;
			}
			case FL_DRAG:
			case FL_RELEASE:
				if(Fl::pushed() == sb) return Fl_Group::handle(event);
				return 1;
			case FL_MOUSEWHEEL:
				return sb->handle(event);
			case FL_FOCUS:
			case FL_UNFOCUS:
				redraw();
				return 1;
			case FL_KEYBOARD: {
				int page = std::max(1, ih() / CELL_H) * cols();
				int cur = sel < 0 ? 0 : sel;
				switch(Fl::event_key()) {
					case FL_Left:      select(sel < 0 ? 0 : cur - 1);     return 1;
					case FL_Right:     select(sel < 0 ? 0 : cur + 1);     return 1;
					case FL_Up:        select(sel < 0 ? 0 : cur - cols()); return 1;
					case FL_Down:      select(sel < 0 ? 0 : cur + cols()); return 1;
					case FL_Page_Up:   select(cur - page);                return 1;
					case FL_Page_Down: select(cur + page);                return 1;
					case FL_Home:      select(0);                         return 1;
					case FL_End:       select((int)items.size() - 1);     return 1;
					case FL_Enter:
					case FL_KP_Enter:
						if(sel >= 0) do_callback();
						return 1;
				}
				return 0;
			}
		}
		return Fl_Group::handle(event);
	}
};

class IconPicker : public Fl_Double_Window {
	Fl_Choice        *category;
	Fl_Input         *search;
	IconGrid         *grid;
	Fl_Box           *chosen;
	Fl_Button        *browse;
	Fl_Return_Button *ok;
	Fl_Button        *cancel;

	std::vector<std::unique_ptr<IconEntry>> all;
	std::unique_ptr<Fl_File_Chooser> file_chooser;
	std::string chosen_label;

	static void filter_cb(Fl_Widget*, void *d) { ((IconPicker*)d)->filter(); }
	static void ok_cb(Fl_Widget*, void *d)     { ((IconPicker*)d)->accept(); }
	static void cancel_cb(Fl_Widget*, void *d) { ((IconPicker*)d)->close(); }
	static void browse_cb(Fl_Widget*, void *d) { ((IconPicker*)d)->browse_file(); }

	/*
	 * Fl_File_Chooser calls back when a file is clicked, and when one is chosen: after
	 * hiding itself (OK, double click) or just before (Enter in the name field). Cancel
	 * clears the name and does not call back. So decide once control is back in the loop.
	 */
	static void file_chosen_cb(Fl_File_Chooser*, void *d) {
		Fl::remove_timeout(file_chosen_check, d);
		Fl::add_timeout(0.0, file_chosen_check, d);
	}

	static void file_chosen_check(void *d) {
		IconPicker *self = (IconPicker*)d;
		Fl_File_Chooser *fc = self->file_chooser.get();
		if(fc->shown() || !fc->value()) return;
		std::string path = fc->value();
		self->finish(path);
	}

	/* list the theme once: names only, nothing is decoded here */
	void read_theme(void) {
		if(!IconLoader::inited()) return;

		std::list<std::string> paths;
		IconLoader::theme()->query_icons(paths, ICON_SIZE_HUGE);

		for(const std::string &p : paths) {
			std::string::size_type slash = p.rfind('/');
			if(slash == std::string::npos || slash == 0) continue;

			std::string file = p.substr(slash + 1);
			std::string::size_type dot = file.rfind('.');
			if(dot == std::string::npos || dot == 0) continue;

			std::string::size_type dslash = p.rfind('/', slash - 1);
			std::string dir = p.substr(dslash == std::string::npos ? 0 : dslash + 1,
			                           slash - (dslash == std::string::npos ? 0 : dslash + 1));

			auto e = std::make_unique<IconEntry>();
			e->name = file.substr(0, dot);
			e->lname = e->name;
			std::transform(e->lname.begin(), e->lname.end(), e->lname.begin(),
			               [](unsigned char c) { return (char)tolower(c); });
			e->path = p;
			e->category = category_of_dir(dir);
			all.push_back(std::move(e));
		}

		/* by name, then category; the first path of a name wins, as in the icon lookup */
		std::stable_sort(all.begin(), all.end(), [](const auto &a, const auto &b) {
			if(a->lname != b->lname) return a->lname < b->lname;
			if(a->name != b->name) return a->name < b->name;
			return a->category < b->category;
		});
	}

	void filter(void) {
		int cat = category->value();
		std::string q = search->value();
		std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)tolower(c); });

		const IconEntry *cur = grid->selected();
		std::string keep = cur ? cur->name : "";

		std::vector<IconEntry*> v;
		const IconEntry *prev = nullptr;
		for(const auto &e : all) {
			if(cat != CAT_ALL && e->category != cat) continue;
			/* the same name in another directory or category: show it once */
			if(prev && prev->name == e->name) continue;
			if(!q.empty() && e->lname.find(q) == std::string::npos) continue;
			v.push_back(e.get());
			prev = e.get();
		}
		grid->set_items(std::move(v), keep);
	}

	void selection_changed(void) {
		const IconEntry *e = grid->selected();
		chosen_label = e ? e->name : "";
		chosen->label(chosen_label.c_str());
		if(e) ok->activate(); else ok->deactivate();
	}

	void accept(void) {
		if(const IconEntry *e = grid->selected())
			finish(e->name);
	}

	void browse_file(void) {
		if(!file_chooser) {
			file_chooser = std::make_unique<Fl_File_Chooser>("/usr/share/icons",
				_("Image files (*.{png,svg,svgz,xpm,jpg,jpeg})"), Fl_File_Chooser::SINGLE, _("Choose icon file"));
			file_chooser->callback(file_chosen_cb, this);
		}
		file_chooser->show();
	}

	void finish(const std::string &icon) {
		IconPickedFn fn = done;
		close();
		if(fn) fn(icon);
	}

public:
	IconPickedFn done;

	IconPicker() : Fl_Double_Window(600, 460, _("Choose icon")) {
		category = new Fl_Choice(70, 10, 190, 25, _("Show:"));
		for(int c = CAT_ALL; c <= CAT_OTHER; c++)
			category->add(category_label(c), 0, nullptr, nullptr, 0);
		category->value(CAT_APPS);
		category->callback(filter_cb, this);

		search = new Fl_Input(340, 10, 250, 25, _("Search:"));
		search->when(FL_WHEN_CHANGED);
		search->callback(filter_cb, this);

		grid = new IconGrid(10, 45, 580, 365);
		grid->callback(ok_cb, this);
		grid->on_select = [this] { selection_changed(); };

		browse = new Fl_Button(10, 425, 100, 25, _("&Browse..."));
		browse->tooltip(_("Use an image file instead of an icon of the theme"));
		browse->callback(browse_cb, this);

		chosen = new Fl_Box(115, 425, 270, 25);
		chosen->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

		ok = new Fl_Return_Button(395, 425, 95, 25, _("&OK"));
		ok->callback(ok_cb, this);
		ok->deactivate();
		cancel = new Fl_Button(495, 425, 95, 25, _("&Cancel"));
		cancel->callback(cancel_cb, this);

		end();
		resizable(grid);
		size_range(420, 300);
		set_non_modal();
		callback(cancel_cb, this);

		fl_register_images();
		read_theme();
		filter();
	}

	void open(void) {
		show();
		Fl::focus(search);
	}

	void close(void) {
		done = nullptr;
		Fl::remove_timeout(file_chosen_check, this);
		if(file_chooser) file_chooser->hide();
		hide();
	}
};

/* created on first use and kept, with the icons already decoded, for the next time */
IconPicker *picker;

}

void icon_picker_show(IconPickedFn done) {
	if(!picker) picker = new IconPicker();
	picker->done = std::move(done);
	picker->open();
}

void icon_picker_raise(void) {
	if(picker && picker->shown())
		edelib::toplevel_raise("ede-desktop", picker->label());
}

void icon_picker_hide(void) {
	if(picker) picker->close();
}
