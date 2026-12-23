// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-menu-edit: the menu editor of EDE. Shows the menu as the start menu reads it, and
// changes it for the user: hide, show, edit, move, new and restore entries.

#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>

#include <edelib/ToolBar.h>
#include <edelib/Ede.h>
#include <edelib/IconLoader.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>

#include "XdgMenuReader.h"
#include "menuedit.h"

using menuedit::Fields;
using menuedit::Origin;

namespace {

constexpr int WIDTH = 640, HEIGHT = 440, MENUS_W = 190, MARGIN = 8, BUTTON_H = 28, STATUS_H = 22;

struct Menu {
	const XdgMenuNode *node;
	std::string label;
	int depth;
};

menuedit::Store store;
XdgMenuNode root;
std::vector<Menu> menus;
std::vector<std::string> all_categories;  // the ones of every menu
std::vector<const XdgMenuItem *> shown;   // the lines of 'entries'

edelib::Window *win;
Fl_Hold_Browser *folders, *entries;
Fl_Button *new_button, *edit_button, *hide_button, *restore_button;
Fl_Check_Button *show_hidden;
Fl_Box *status;

// FLTK labels read '@' as a symbol
std::string label_text(const std::string &text) {
	std::string ret;
	for (char c : text) {
		ret += c;
		if (c == '@') ret += '@';
	}
	return ret;
}

Fl_Image *icon_of(const std::string &name) {
	if (name.empty() || !edelib::IconLoader::inited()) return nullptr;
	return edelib::IconLoader::get(name.c_str(), edelib::ICON_SIZE_SMALL);
}

void add_menus(const XdgMenuNode &node, int depth) {
	menus.push_back({&node, depth < 0 ? std::string(_("Top of the menu")) : node.name, depth < 0 ? 0 : depth});
	all_categories.insert(all_categories.end(), node.categories.begin(), node.categories.end());
	for (const XdgMenuNode &sub : node.submenus) add_menus(sub, depth + 1);
}

const XdgMenuItem *selected() {
	const int line = entries->value();
	return line > 0 && line <= static_cast<int>(shown.size()) ? shown[line - 1] : nullptr;
}

void update_buttons() {
	const XdgMenuItem *item = selected();
	auto enable = [](Fl_Widget *w, bool on) {
		if (on) w->activate();
		else w->deactivate();
	};

	enable(new_button, !menus.empty());
	enable(edit_button, item != nullptr);
	enable(hide_button, item != nullptr);
	hide_button->label(item && item->hidden ? _("&Show") : _("&Hide"));

	const Origin from = item ? menuedit::origin(store, item->id, item->path) : Origin::SYSTEM;
	restore_button->label(from == Origin::OWN ? _("&Delete") : _("&Restore"));
	enable(restore_button, item && from != Origin::SYSTEM);

	status->copy_label(item ? label_text(item->comment).c_str() : "");
	win->redraw();
}

void fill_entries(const std::string &select = "") {
	const int line = folders->value();
	const int top = entries->topline();

	entries->clear();
	shown.clear();
	if (line > 0 && line <= static_cast<int>(menus.size())) {
		for (const XdgMenuItem &item : menus[line - 1].node->items) {
			if (item.hidden && !show_hidden->value()) continue;
			std::string text = item.name;
			if (item.hidden) text += std::string(" ") + _("(hidden)");
			entries->add(text.c_str());
			shown.push_back(&item);
			entries->icon(entries->size(), icon_of(item.icon));
			if (item.id == select) entries->value(entries->size());
		}
	}
	if (top > 1 && top <= entries->size()) entries->topline(top);
	if (entries->value()) entries->make_visible(entries->value());
	update_buttons();
}

// read the menu again, keeping the menu that is shown and selecting 'select'
void load(const std::string &select = "") {
	const std::string current =
	    folders->value() ? menus[folders->value() - 1].label : std::string();

	shown.clear();
	entries->clear();
	folders->clear();
	menus.clear();
	all_categories.clear();
	root = {};
	if (xdg_menu_tree(root)) add_menus(root, -1);

	for (const Menu &menu : menus) {
		folders->add((std::string(menu.depth * 3, ' ') + menu.label).c_str());
		folders->icon(folders->size(), icon_of(menu.node->icon.empty() ? "folder" : menu.node->icon));
		if (menu.label == current) folders->value(folders->size());
	}
	if (!folders->value() && folders->size()) folders->value(1);

	// where the entry is now, after a move
	bool here = false;
	if (!select.empty() && folders->value())
		for (const XdgMenuItem &item : menus[folders->value() - 1].node->items) here = here || item.id == select;
	for (size_t i = 0; !select.empty() && !here && i < menus.size(); i++)
		for (const XdgMenuItem &item : menus[i].node->items)
			if (!here && item.id == select) {
				folders->value(static_cast<int>(i) + 1);
				here = true;
			}
	fill_entries(select);
}

// ---- the dialog of an entry ----

struct Dialog {
	Fl_Input *name, *comment, *command, *icon;
	Fl_Choice *menu;
	Fl_Check_Button *terminal;
	bool accepted = false;
};

void choose_file(Fl_Input *input, const char *title, const char *filter, const char *folder) {
	Fl_Native_File_Chooser chooser;
	chooser.title(title);
	chooser.type(Fl_Native_File_Chooser::BROWSE_FILE);
	if (filter) chooser.filter(filter);
	chooser.directory(folder);
	if (chooser.show() == 0) input->value(chooser.filename());
}

// false if cancelled; 'menu_index' is into 'menus'
bool ask(const char *title, Fields &fields, int &menu_index) {
	constexpr int W = 430, H = 250, X = 110, ROW = 32, FIELD = W - X - MARGIN, SHORT = FIELD - 90;
	Dialog d;

	edelib::Window dialog(W, H, title);
	d.name = new Fl_Input(X, MARGIN, FIELD, 26, _("Name:"));
	d.comment = new Fl_Input(X, MARGIN + ROW, FIELD, 26, _("Description:"));
	d.command = new Fl_Input(X, MARGIN + 2 * ROW, SHORT, 26, _("Command:"));
	Fl_Button browse(X + SHORT + 5, MARGIN + 2 * ROW, 85, 26, _("Browse..."));
	d.icon = new Fl_Input(X, MARGIN + 3 * ROW, SHORT, 26, _("Icon:"));
	Fl_Button browse_icon(X + SHORT + 5, MARGIN + 3 * ROW, 85, 26, _("Browse..."));
	d.menu = new Fl_Choice(X, MARGIN + 4 * ROW, FIELD, 26, _("Menu:"));
	d.terminal = new Fl_Check_Button(X, MARGIN + 5 * ROW, FIELD, 26, _("Run in a terminal"));
	Fl_Button ok(W - 2 * (90 + MARGIN), H - BUTTON_H - MARGIN, 90, BUTTON_H, _("&OK"));
	Fl_Button cancel(W - 90 - MARGIN, H - BUTTON_H - MARGIN, 90, BUTTON_H, _("&Cancel"));
	dialog.end();

	d.name->value(fields.name.c_str());
	d.comment->value(fields.comment.c_str());
	d.command->value(fields.command.c_str());
	d.icon->value(fields.icon.c_str());
	d.terminal->value(fields.terminal);
	for (size_t i = 0; i < menus.size(); i++) {
		// add() reads '/', '&' and '_' of its text: put the name in afterwards
		const int at = d.menu->add(std::to_string(i).c_str());
		d.menu->replace(at, (std::string(menus[i].depth * 3, ' ') + label_text(menus[i].label)).c_str());
	}
	d.menu->value(menu_index);

	browse.callback([](Fl_Widget *, void *v) {
		choose_file(static_cast<Dialog *>(v)->command, _("Choose a program"), nullptr, "/usr/bin");
	}, &d);
	browse_icon.callback([](Fl_Widget *, void *v) {
		choose_file(static_cast<Dialog *>(v)->icon, _("Choose an icon"), "*.{png,svg,xpm}", "/usr/share/icons");
	}, &d);
	cancel.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	ok.callback([](Fl_Widget *w, void *v) {
		Dialog &d = *static_cast<Dialog *>(v);
		if (!*d.name->value()) {
			edelib::alert(_("The entry needs a name."));
		} else if (!menuedit::command_found(d.command->value())) {
			edelib::alert(_("The program of the command was not found."));
		} else {
			d.accepted = true;
			w->window()->hide();
		}
	}, &d);

	dialog.set_modal();
	dialog.show();
	while (dialog.shown()) Fl::wait();

	if (!d.accepted) return false;
	fields = {d.name->value(), d.comment->value(), d.command->value(), d.icon->value(),
	          d.terminal->value() != 0};
	menu_index = d.menu->value();
	return true;
}

std::string category_of(int menu_index) {
	const XdgMenuNode &node = *menus[menu_index].node;
	return node.categories.empty() ? std::string() : node.categories.front();
}

void failed() { edelib::alert(_("The change could not be saved.")); }

void new_entry(Fl_Widget *, void *) {
	if (menus.empty()) return;
	Fields fields;
	int menu = folders->value() ? folders->value() - 1 : 0;
	if (!ask(_("New entry"), fields, menu)) return;

	const std::string id =
	    menuedit::create(store, fields, menuedit::moved_categories("", all_categories, category_of(menu)));
	if (id.empty()) failed();
	load(id);
}

void edit_entry(Fl_Widget *, void *) {
	const XdgMenuItem *item = selected();
	if (!item) return;
	const std::string id = item->id, path = item->path;

	Fields before;
	if (!menuedit::read(path, before)) {
		failed();
		return load();
	}

	Fields after = before;
	const int from = folders->value() - 1;
	int menu = from;
	if (!ask(_("Edit entry"), after, menu)) return;

	std::string categories;
	if (menu != from)
		categories = menuedit::moved_categories(menuedit::categories_of(path), all_categories, category_of(menu));
	if (!menuedit::save(store, id, path, before, after, menu != from ? &categories : nullptr)) failed();
	load(id);
}

void hide_entry(Fl_Widget *, void *) {
	const XdgMenuItem *item = selected();
	if (!item) return;
	const std::string id = item->id;
	if (!menuedit::set_hidden(store, id, item->path, !item->hidden)) failed();
	load(id);
}

void restore_entry(Fl_Widget *, void *) {
	const XdgMenuItem *item = selected();
	if (!item) return;
	const std::string id = item->id, path = item->path;
	const bool own = menuedit::origin(store, id, path) == Origin::OWN;

	const std::string question =
	    own ? _("Delete this entry?") : _("Undo your changes to this entry?");
	if (!edelib::ask("%s\n\n%s", question.c_str(), label_text(item->name).c_str())) return;

	if (!menuedit::remove(store, id, path)) failed();
	load(id);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-menu-edit");
	edelib::IconLoader::init();
	store = menuedit::default_store();

	win = new edelib::Window(WIDTH, HEIGHT, _("Menu Editor"));
	const int list_h = HEIGHT - 3 * MARGIN - BUTTON_H - STATUS_H;
	folders = new Fl_Hold_Browser(MARGIN, MARGIN, MENUS_W, list_h);
	entries = new Fl_Hold_Browser(2 * MARGIN + MENUS_W, MARGIN, WIDTH - MENUS_W - 3 * MARGIN, list_h);
	// names are shown as they are
	folders->format_char(0);
	entries->format_char(0);
	status = new Fl_Box(MARGIN, 2 * MARGIN + list_h - 4, WIDTH - 2 * MARGIN, STATUS_H);
	status->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

	const int y = HEIGHT - BUTTON_H - MARGIN;
	show_hidden = new Fl_Check_Button(MARGIN, y, MENUS_W, BUTTON_H, _("Show hidden entries"));
	show_hidden->value(1);
	const int x = 2 * MARGIN + MENUS_W, w = (WIDTH - x - 4 * MARGIN) / 4;
	new_button = new Fl_Button(x, y, w, BUTTON_H, _("&New..."));
	edelib::button_icon(new_button, "list-add");
	edit_button = new Fl_Button(x + (w + MARGIN), y, w, BUTTON_H, _("&Edit..."));
	edelib::button_icon(edit_button, "document-edit");
	hide_button = new Fl_Button(x + 2 * (w + MARGIN), y, w, BUTTON_H, _("&Hide"));
	edelib::button_icon(hide_button, "view-hidden");
	restore_button = new Fl_Button(x + 3 * (w + MARGIN), y, w, BUTTON_H, _("&Restore"));
	edelib::button_icon(restore_button, "edit-undo");
	win->end();
	win->resizable(entries);
	win->size_range(520, 300);

	folders->callback([](Fl_Widget *, void *) {
		entries->value(0);
		entries->topline(1);
		fill_entries();
	});
	entries->callback([](Fl_Widget *, void *) {
		update_buttons();
		if (Fl::event_clicks() && selected()) {
			Fl::event_clicks(0);
			edit_entry(nullptr, nullptr);
		}
	});
	entries->when(FL_WHEN_CHANGED | FL_WHEN_NOT_CHANGED);
	show_hidden->callback([](Fl_Widget *, void *) {
		fill_entries(selected() ? selected()->id : std::string());
	});
	new_button->callback(new_entry);
	edit_button->callback(edit_entry);
	hide_button->callback(hide_entry);
	restore_button->callback(restore_entry);

	load();
	win->show(argc, argv);
	if (menus.empty()) edelib::alert(_("The menu could not be read."));
	return Fl::run();
}
