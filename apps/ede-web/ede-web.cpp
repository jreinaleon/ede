// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-web: the web browser of EDE. The window is FLTK; the pages are drawn by WPE WebKit
// (engine/). Tabs, bookmarks, history, downloads and search in the page.

#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/Nls.h>
#include <config.h>

#include "address.h"
#include "engine.h"
#include "library.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int MB = 25, TOOL = 34, TABS = 26, STATUS = 20, FIND = 32;

struct Settings {
	std::string homepage = "about:blank";
	std::string search;
	std::string download_dir;
	long history_size = 1000;
	long zoom = 100;
};

Settings settings;
std::unique_ptr<web::Engine> engine;
std::unique_ptr<web::Bookmarks> bookmarks;
std::unique_ptr<web::History> history;

// FLTK reads '@' in a label as the start of a symbol and '&' as a shortcut mark
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@' || c == '&') out += c;
	}
	return out;
}

std::string home_dir() {
	const char *h = std::getenv("HOME");
	return h && *h ? h : "/";
}

std::string xdg(const char *variable, const char *fallback) {
	const char *v = std::getenv(variable);
	return v && *v == '/' ? v : home_dir() + fallback;
}

// The download folder of the user: XDG_DOWNLOAD_DIR of user-dirs.dirs, else ~/Downloads
std::string default_download_dir() {
	std::ifstream in(xdg("XDG_CONFIG_HOME", "/.config") + "/user-dirs.dirs");
	for (std::string line; std::getline(in, line);) {
		if (line.rfind("XDG_DOWNLOAD_DIR=\"", 0) != 0 || line.size() < 19 || line.back() != '"') continue;
		std::string v = line.substr(18, line.size() - 19);
		if (v.rfind("$HOME/", 0) == 0) v = home_dir() + v.substr(5);
		if (!v.empty() && v[0] == '/') return v;
	}
	return home_dir() + "/Downloads";
}

void load_settings() {
	edelib::Db db;
	if (!db.open_default()) return;
	settings.homepage = db.get("web.homepage", "about:blank");
	settings.search = db.get("web.search", "");
	settings.download_dir = db.get("web.download_dir", "");
	settings.history_size = std::clamp(db.get_long("web.history_size", 1000), 0L, 100000L);
	settings.zoom = std::clamp(db.get_long("web.zoom", 100), 30L, 300L);
}

bool save_setting(const char *key, const std::string &value) {
	edelib::Db db;
	return db.open_default(true) && db.set(key, value);
}

class BrowserWindow;
void later(std::function<void()> work);
bool zoom_in_key();

// A button of the tab bar: click shows the tab, middle click closes it
class TabButton : public Fl_Button {
public:
	TabButton(BrowserWindow &w, web::Page &p) : Fl_Button(0, 0, 10, TABS), win(w), page(p) {
		align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
		box(FL_THIN_UP_BOX);
		visible_focus(0);
	}
	int handle(int event) override;
	BrowserWindow &win;
	web::Page &page;
};

struct Tab {
	web::Page *page = nullptr;
	TabButton *button = nullptr;
	double zoom = 1;
};

class BrowserWindow : public edelib::Window, public web::Host {
public:
	BrowserWindow(int w, int h);

	int handle(int event) override;

	web::Page *add_tab(const std::string &uri, bool foreground, web::Page *related);
	void remove_tab(web::Page &page);
	void show_tab(std::size_t i);
	web::Page *current() { return tabs.empty() ? nullptr : tabs[active].page; }
	std::size_t index_of(const web::Page &p) const;
	void go(const std::string &typed);
	void set_zoom(double factor);
	double zoom_now() const { return tabs.empty() ? 1 : tabs[active].zoom; }
	void open_find();
	void close_find();
	void find_next(bool forward);
	void say(const std::string &text);
	void focus_address();
	void toggle_fullscreen(bool on);
	void layout();
	void next_tab(int step);
	void bookmark_current();

	// web::Host
	bool reserved_key() override;
	void changed(web::Page &page) override;
	void visited(web::Page &page) override;
	void hover(web::Page &page, const std::string &uri) override;
	web::Page *open_tab(web::Page &opener, bool foreground) override;
	void close_tab(web::Page &page) override;
	void alert(web::Page &page, std::string text, std::function<void()> done) override;
	void confirm(web::Page &page, std::string text, std::function<void(bool)> done) override;
	void prompt(web::Page &page, std::string text, std::string value,
	            std::function<void(std::optional<std::string>)> done) override;
	void permission(web::Page &page, web::Permission what, std::function<void(bool)> done) override;
	void credentials(web::Page &page, std::string where,
	                 std::function<void(std::optional<std::pair<std::string, std::string>>)> done) override;
	void choose_files(web::Page &page, bool many, std::function<void(std::vector<std::string>)> done) override;
	void menu(web::Page &page, std::vector<web::Choice> entries, int x, int y,
	          std::function<void(std::optional<int>)> done) override;
	std::string download_to(const std::string &suggested) override;
	void download_state(const std::string &path, double fraction, bool finished, const std::string &error) override;
	void fullscreen(web::Page &page, bool on) override;

	std::vector<Tab> tabs;
	std::size_t active = 0;
	int downloading = 0;

private:
	void show_current();
	void layout_tabs();

	Fl_Menu_Bar *bar;
	Fl_Group *tool;
	Fl_Button *back_button, *forward_button, *reload_button, *mark_button;
	Fl_Box *lock_box;
	Fl_Input *address;
	Fl_Group *tab_bar;
	Fl_Group *content;
	Fl_Group *find_bar;
	Fl_Input *find_input;
	Fl_Box *status;
	bool full = false;
};

int TabButton::handle(int event) {
	if (event == FL_PUSH && Fl::event_button() == FL_MIDDLE_MOUSE) {
		// the button cannot be deleted while it handles its own event
		Fl::add_timeout(0, [](void *data) {
			auto *b = static_cast<TabButton *>(data);
			b->win.remove_tab(b->page);
		}, this);
		return 1;
	}
	return Fl_Button::handle(event);
}

BrowserWindow *main_window;

// ---- small dialogs ----

// A modal window with fields and OK/Cancel; the fields keep their values
bool run_dialog(Fl_Double_Window &dialog, Fl_Button &ok, Fl_Button &cancel) {
	bool accepted = false;
	ok.callback([](Fl_Widget *w, void *data) {
		*static_cast<bool *>(data) = true;
		w->window()->hide();
	}, &accepted);
	cancel.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	dialog.set_modal();
	dialog.show();
	while (dialog.shown()) Fl::wait();
	return accepted;
}

void preferences_dialog() {
	const int W = 460, H = 230, LX = 150, IW = W - LX - 10;
	Fl_Double_Window dialog(W, H, _("Browser Preferences"));
	Fl_Input home(LX, 10, IW, 26, _("Home page:"));
	Fl_Input search(LX, 44, IW, 26, _("Search address:"));
	search.tooltip(_("The words replace %s. Empty: what is typed is always an address."));
	Fl_Input folder(LX, 78, IW, 26, _("Download folder:"));
	folder.tooltip(_("Empty: the download folder of your account."));
	Fl_Int_Input entries(LX, 112, 90, 26, _("History entries:"));
	entries.tooltip(_("0: keep no history."));
	Fl_Int_Input zoom(LX, 146, 90, 26, _("Page zoom (%):"));
	Fl_Return_Button ok(W - 200, H - 38, 90, 28, _("OK"));
	Fl_Button cancel(W - 100, H - 38, 90, 28, _("Cancel"));
	dialog.end();
	home.value(settings.homepage.c_str());
	search.value(settings.search.c_str());
	folder.value(settings.download_dir.c_str());
	entries.value(std::to_string(settings.history_size).c_str());
	zoom.value(std::to_string(settings.zoom).c_str());
	if (!run_dialog(dialog, ok, cancel)) return;

	Settings next;
	next.homepage = home.value();
	next.search = search.value();
	next.download_dir = folder.value();
	next.history_size = std::clamp(std::atol(entries.value()), 0L, 100000L);
	next.zoom = std::clamp(std::atol(zoom.value()), 30L, 300L);
	bool saved = save_setting("web.homepage", next.homepage);
	saved = save_setting("web.search", next.search) && saved;
	saved = save_setting("web.download_dir", next.download_dir) && saved;
	saved = save_setting("web.history_size", std::to_string(next.history_size)) && saved;
	saved = save_setting("web.zoom", std::to_string(next.zoom)) && saved;
	if (!saved) fl_alert("%s", _("The settings could not be saved."));
	settings = next;
	history->set_limit(std::size_t(settings.history_size));
	history->save();
	main_window->set_zoom(double(settings.zoom) / 100);
}

// The list of bookmarks or of the history: open, delete
void library_window(bool marks) {
	const int W = 560, H = 380;
	Fl_Double_Window dialog(W, H, marks ? _("Bookmarks") : _("History"));
	Fl_Input filter(70, 8, W - 80, 26, _("Find:"));
	filter.when(FL_WHEN_CHANGED);
	Fl_Hold_Browser list(10, 42, W - 20, H - 90);
	list.has_scrollbar(Fl_Browser_::VERTICAL);
	Fl_Return_Button open(10, H - 38, 100, 28, _("Open"));
	Fl_Button remove(120, H - 38, 130, 28, marks ? _("Delete") : _("Delete all"));
	Fl_Button close(W - 110, H - 38, 100, 28, _("Close"));
	dialog.resizable(list);
	dialog.end();

	struct State {
		bool marks;
		Fl_Input *filter;
		Fl_Hold_Browser *list;
		std::vector<web::Entry> shown;
		void fill() {
			const std::string text = filter->value();
			shown.clear();
			if (marks) {
				for (const web::Entry &e : bookmarks->all())
					if (e.uri.find(text) != std::string::npos || e.title.find(text) != std::string::npos)
						shown.push_back(e);
			} else
				shown = history->matching(text, 500);
			list->clear();
			for (const web::Entry &e : shown)  // "@.": no format codes
				list->add(("@." + (e.title.empty() ? e.uri : e.title + "   \xe2\x80\x94   " + e.uri)).c_str());
		}
	} state{marks, &filter, &list, {}};
	state.fill();

	static std::string chosen;
	chosen.clear();
	auto take = [](Fl_Widget *w, void *data) {
		auto *s = static_cast<State *>(data);
		const int i = s->list->value();
		if (i < 1) return;
		chosen = s->shown[std::size_t(i - 1)].uri;
		w->window()->hide();
	};
	filter.callback([](Fl_Widget *, void *data) { static_cast<State *>(data)->fill(); }, &state);
	open.callback(take, &state);
	list.callback([](Fl_Widget *w, void *data) {
		auto *s = static_cast<State *>(data);
		if (Fl::event_clicks() == 0 || s->list->value() < 1) return;
		Fl::event_clicks(0);
		chosen = s->shown[std::size_t(s->list->value() - 1)].uri;
		w->window()->hide();
	}, &state);
	remove.callback([](Fl_Widget *, void *data) {
		auto *s = static_cast<State *>(data);
		if (s->marks) {
			const int i = s->list->value();
			if (i < 1) return;
			bookmarks->remove(s->shown[std::size_t(i - 1)].uri);
		} else {
			if (fl_choice("%s", _("Cancel"), _("Delete"), nullptr, _("Delete the whole history?")) != 1) return;
			history->clear();
			history->save();
		}
		s->fill();
	}, &state);
	close.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	dialog.set_modal();
	dialog.show();
	while (dialog.shown()) Fl::wait();
	if (!chosen.empty() && main_window->current()) main_window->current()->load(chosen);
}

// ---- actions ----

web::Page *page() { return main_window->current(); }

void new_tab_cb(Fl_Widget *, void *) {
	main_window->add_tab(settings.homepage, true, nullptr);
	main_window->focus_address();
}
void close_tab_cb(Fl_Widget *, void *) {
	if (page()) main_window->remove_tab(*page());
}
void quit_cb(Fl_Widget *, void *) { main_window->hide(); }
void open_file_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Open File"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	if (fc.show() == 0 && page()) page()->load(web::address_of(fc.filename(), ""));
}
void address_focus_cb(Fl_Widget *, void *) { main_window->focus_address(); }
void back_cb(Fl_Widget *, void *) {
	if (page()) page()->back();
}
void forward_cb(Fl_Widget *, void *) {
	if (page()) page()->forward();
}
void reload_cb(Fl_Widget *, void *) {
	if (page()) page()->reload();
}
void reload_stop_cb(Fl_Widget *, void *) {
	if (!page()) return;
	if (page()->loading()) page()->stop();
	else page()->reload();
}
void home_cb(Fl_Widget *, void *) {
	if (page()) page()->load(settings.homepage);
}
void copy_cb(Fl_Widget *, void *) {
	if (page()) page()->edit("Copy");
}
void cut_cb(Fl_Widget *, void *) {
	if (page()) page()->edit("Cut");
}
void paste_cb(Fl_Widget *, void *) {
	if (page()) page()->edit("Paste");
}
void select_all_cb(Fl_Widget *, void *) {
	if (page()) page()->edit("SelectAll");
}
void find_cb(Fl_Widget *, void *) { main_window->open_find(); }
void find_next_cb(Fl_Widget *, void *) { main_window->find_next(true); }
void find_previous_cb(Fl_Widget *, void *) { main_window->find_next(false); }
void preferences_cb(Fl_Widget *, void *) { preferences_dialog(); }
void zoom_in_cb(Fl_Widget *, void *) { main_window->set_zoom(main_window->zoom_now() * 1.1); }
void zoom_out_cb(Fl_Widget *, void *) { main_window->set_zoom(main_window->zoom_now() / 1.1); }
void zoom_reset_cb(Fl_Widget *, void *) { main_window->set_zoom(double(settings.zoom) / 100); }
void fullscreen_cb(Fl_Widget *, void *) { main_window->toggle_fullscreen(!main_window->fullscreen_active()); }
void bookmark_cb(Fl_Widget *, void *) { main_window->bookmark_current(); }
void bookmarks_cb(Fl_Widget *, void *) { library_window(true); }
void history_cb(Fl_Widget *, void *) { library_window(false); }
void clear_data_cb(Fl_Widget *, void *) {
	if (fl_choice("%s", _("Cancel"), _("Delete"), nullptr,
	              _("Delete the history, the cookies and the data of the web sites?")) != 1)
		return;
	history->clear();
	history->save();
	engine->clear_site_data();
}
void about_cb(Fl_Widget *, void *) {
	const std::string text = std::string(_("Web Browser")) + " " + EDE_SERIES + "\n" + engine->name();
	fl_message_title(_("About"));
	fl_message("%s", text.c_str());
}

Fl_Menu_Item menu_items[] = {
    {N_("&File"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("New &tab"), FL_CTRL + 't', new_tab_cb},
    {N_("&Open file..."), FL_CTRL + 'o', open_file_cb},
    {N_("Open &address"), FL_CTRL + 'l', address_focus_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Close tab"), FL_CTRL + 'w', close_tab_cb},
    {N_("&Quit"), FL_CTRL + 'q', quit_cb},
    {nullptr},
    {N_("&Edit"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("Cu&t"), 0, cut_cb},
    {N_("&Copy"), 0, copy_cb},
    {N_("&Paste"), 0, paste_cb},
    {N_("Select &all"), 0, select_all_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Find in the page..."), FL_CTRL + 'f', find_cb},
    {N_("Find &next"), FL_CTRL + 'g', find_next_cb},
    {N_("Find pre&vious"), FL_CTRL + FL_SHIFT + 'g', find_previous_cb, nullptr, FL_MENU_DIVIDER},
    {N_("P&references..."), 0, preferences_cb},
    {nullptr},
    {N_("&View"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Reload"), FL_F + 5, reload_cb, nullptr, FL_MENU_DIVIDER},
    {N_("Zoom &in"), FL_CTRL + '+', zoom_in_cb},
    {N_("Zoom &out"), FL_CTRL + '-', zoom_out_cb},
    {N_("&Normal size"), FL_CTRL + '0', zoom_reset_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Full screen"), FL_F + 11, fullscreen_cb},
    {nullptr},
    {N_("&Go"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Back"), FL_ALT + FL_Left, back_cb},
    {N_("&Forward"), FL_ALT + FL_Right, forward_cb},
    {N_("&Home page"), FL_ALT + FL_Home, home_cb, nullptr, FL_MENU_DIVIDER},
    {N_("H&istory..."), FL_CTRL + 'h', history_cb},
    {N_("&Delete browsing data..."), 0, clear_data_cb},
    {nullptr},
    {N_("&Bookmarks"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Add this page"), FL_CTRL + 'd', bookmark_cb},
    {N_("&Show bookmarks..."), FL_CTRL + 'b', bookmarks_cb},
    {nullptr},
    {N_("&Help"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&About"), 0, about_cb},
    {nullptr},
    {nullptr}};

// ---- the window ----

Fl_Button *tool_button(int x, const char *label, Fl_Callback *cb, const char *tip) {
	auto *b = new Fl_Button(x, MB + 3, 30, 28, label);
	b->callback(cb);
	b->tooltip(tip);
	b->visible_focus(0);
	return b;
}

// the icon of the theme instead of the symbol, when there is one
Fl_Button *themed(Fl_Button *b, const char *name) {
	if (edelib::button_icon(b, name)) b->label(nullptr);
	return b;
}

BrowserWindow::BrowserWindow(int w, int h) : edelib::Window(w, h, _("Web Browser")) {
	bar = new Fl_Menu_Bar(0, 0, w, MB);
	ede_translate_menu(menu_items);
	bar->menu(menu_items);

	tool = new Fl_Group(0, MB, w, TOOL);
	back_button = themed(tool_button(3, "@<-", back_cb, _("Back")), "go-previous");
	forward_button = themed(tool_button(35, "@->", forward_cb, _("Forward")), "go-next");
	reload_button = themed(tool_button(67, "@reload", reload_stop_cb, _("Reload")), "view-refresh");
	themed(tool_button(99, "\xe2\x8c\x82", home_cb, _("Home page")), "go-home");
	lock_box = new Fl_Box(132, MB + 3, 24, 28);
	address = new Fl_Input(156, MB + 4, w - 156 - 38, 26);
	address->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	address->callback([](Fl_Widget *widget, void *) {
		main_window->go(static_cast<Fl_Input *>(widget)->value());
	});
	mark_button = tool_button(w - 34, "\xe2\x98\x86", bookmark_cb, _("Add this page to the bookmarks"));
	tool->resizable(address);
	tool->end();

	tab_bar = new Fl_Group(0, MB + TOOL, w, TABS);
	tab_bar->box(FL_FLAT_BOX);
	tab_bar->resizable(nullptr);
	tab_bar->end();

	content = new Fl_Group(0, MB + TOOL, w, h - MB - TOOL - STATUS);
	content->box(FL_FLAT_BOX);
	content->color(FL_WHITE);
	content->end();

	find_bar = new Fl_Group(0, h - STATUS - FIND, w, FIND);
	find_bar->box(FL_FLAT_BOX);
	find_input = new Fl_Input(70, h - STATUS - FIND + 3, 260, 26, _("Find:"));
	find_input->when(FL_WHEN_CHANGED | FL_WHEN_ENTER_KEY_ALWAYS);
	find_input->callback([](Fl_Widget *, void *) { main_window->find_next(!Fl::event_shift()); });
	auto *previous = new Fl_Button(335, h - STATUS - FIND + 3, 30, 26, "@8->");
	themed(previous, "go-up");
	previous->callback(find_previous_cb);
	auto *next = new Fl_Button(367, h - STATUS - FIND + 3, 30, 26, "@2->");
	themed(next, "go-down");
	next->callback(find_next_cb);
	auto *done = new Fl_Button(399, h - STATUS - FIND + 3, 30, 26, "@1+");
	themed(done, "window-close");
	done->callback([](Fl_Widget *, void *) { main_window->close_find(); });
	find_bar->resizable(nullptr);
	find_bar->end();
	find_bar->hide();

	status = new Fl_Box(0, h - STATUS, w, STATUS);
	status->box(FL_FLAT_BOX);
	status->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	status->labelsize(11);

	resizable(content);
	size_range(420, 260);
	end();
}

// Places everything that depends on the number of tabs, the find bar and full screen
void BrowserWindow::layout() {
	const bool chrome = !full;
	const bool show_tabs = chrome && tabs.size() > 1;
	if (chrome) {
		bar->show();
		tool->show();
		status->show();
	} else {
		bar->hide();
		tool->hide();
		status->hide();
		find_bar->hide();
	}
	if (show_tabs) tab_bar->show();
	else tab_bar->hide();
	bar->resize(0, 0, w(), MB);
	tool->resize(0, MB, w(), TOOL);
	tab_bar->resize(0, MB + TOOL, w(), TABS);
	const int top = chrome ? MB + TOOL + (show_tabs ? TABS : 0) : 0;
	const int below = chrome ? STATUS + (find_bar->visible() ? FIND : 0) : 0;
	content->resize(0, top, w(), h() - top - below);
	for (Tab &t : tabs) t.page->resize(0, top, w(), h() - top - below);
	find_bar->position(0, h() - STATUS - FIND);
	status->resize(0, h() - STATUS, w(), STATUS);
	layout_tabs();
	init_sizes();
	redraw();
}

void BrowserWindow::layout_tabs() {
	if (tabs.empty()) return;
	const int width = std::min(220, w() / int(tabs.size()));
	for (std::size_t i = 0; i < tabs.size(); i++) {
		tabs[i].button->resize(int(i) * width, tab_bar->y(), width, TABS);
		tabs[i].button->box(i == active ? FL_THIN_DOWN_BOX : FL_THIN_UP_BOX);
		tabs[i].button->labelfont(i == active ? FL_HELVETICA_BOLD : FL_HELVETICA);
	}
	tab_bar->redraw();
}

std::size_t BrowserWindow::index_of(const web::Page &p) const {
	std::size_t i = 0;
	while (i < tabs.size() && tabs[i].page != &p) i++;
	return i;
}

web::Page *BrowserWindow::add_tab(const std::string &uri, bool foreground, web::Page *related) {
	// a page that opens tabs without end must not fill the machine
	if (tabs.size() >= 50) return nullptr;
	web::Page *p = engine->page(content->x(), content->y(), content->w(), content->h(), *this, related);
	if (!p) return nullptr;
	content->add(p);
	auto *b = new TabButton(*this, *p);
	b->copy_label(_("New tab"));
	b->callback([](Fl_Widget *widget, void *) {
		auto *button = static_cast<TabButton *>(widget);
		button->win.show_tab(button->win.index_of(button->page));
	});
	tab_bar->add(b);
	tabs.push_back({p, b, double(settings.zoom) / 100});
	p->zoom(tabs.back().zoom);
	if (foreground || tabs.size() == 1) active = tabs.size() - 1;
	layout();
	show_current();
	if (!uri.empty()) p->load(uri);
	return p;
}

void BrowserWindow::remove_tab(web::Page &p) {
	const std::size_t i = index_of(p);
	if (i == tabs.size()) return;
	if (tabs.size() == 1) {  // the last tab: the browser ends
		hide();
		return;
	}
	Fl::delete_widget(tabs[i].button);
	tab_bar->remove(tabs[i].button);
	content->remove(tabs[i].page);
	Fl::delete_widget(tabs[i].page);
	tabs.erase(tabs.begin() + std::ptrdiff_t(i));
	if (active > i || active >= tabs.size()) active--;
	layout();
	show_current();
}

void BrowserWindow::show_tab(std::size_t i) {
	if (i >= tabs.size()) return;
	active = i;
	close_find();
	layout_tabs();
	show_current();
}

void BrowserWindow::next_tab(int step) {
	const int n = int(tabs.size());
	if (n > 1) show_tab(std::size_t((int(active) + step + n) % n));
}

void BrowserWindow::show_current() {
	// asked before hiding: FLTK moves the focus when the focused page is hidden
	const bool typing = Fl::focus() == address;
	for (std::size_t i = 0; i < tabs.size(); i++) {
		if (i == active) tabs[i].page->show();
		else tabs[i].page->hide();
	}
	if (!current()) return;
	if (typing) address->take_focus();
	else current()->take_focus();
	changed(*current());
}

void BrowserWindow::changed(web::Page &p) {
	const std::size_t i = index_of(p);
	if (i == tabs.size()) return;
	std::string title = p.title();
	if (title.empty()) title = p.uri().empty() || p.uri() == "about:blank" ? _("New tab") : p.uri();
	tabs[i].button->copy_label(literal(title).c_str());
	tabs[i].button->copy_tooltip(literal(title).c_str());
	tabs[i].button->redraw();
	if (i != active) return;

	copy_label((title + " \xe2\x80\x93 " + _("Web Browser")).c_str());
	// what the user is typing is not overwritten
	if (Fl::focus() != address) {
		const std::string uri = p.uri() == "about:blank" ? "" : p.uri();
		address->value(uri.c_str());
		address->insert_position(0);
	}
	if (p.can_back()) back_button->activate();
	else back_button->deactivate();
	if (p.can_forward()) forward_button->activate();
	else forward_button->deactivate();
	if (edelib::button_icon(reload_button, p.loading() ? "process-stop" : "view-refresh"))
		reload_button->label(nullptr);
	else
		reload_button->label(p.loading() ? "@1+" : "@reload");
	reload_button->tooltip(p.loading() ? _("Stop") : _("Reload"));
	reload_button->redraw();
	const bool https = p.uri().rfind("https:", 0) == 0;
	lock_box->label(!https ? "" : p.secure() ? "\xf0\x9f\x94\x92" : "!");
	lock_box->tooltip(!https ? nullptr : p.secure() ? _("Secure connection") : _("The connection is not secure"));
	lock_box->redraw();
	mark_button->label(bookmarks->has(p.uri()) ? "\xe2\x98\x85" : "\xe2\x98\x86");
	mark_button->redraw();
	if (p.loading()) say(std::string(_("Loading...")) + " " + std::to_string(std::lround(p.progress() * 100)) + " %");
	else if (!downloading) say("");
}

void BrowserWindow::visited(web::Page &p) {
	history->visit(p.uri(), p.title(), static_cast<long long>(std::time(nullptr)));
	history->save();
}

void BrowserWindow::hover(web::Page &p, const std::string &uri) {
	if (&p == current()) say(uri);
}

void BrowserWindow::say(const std::string &text) {
	status->copy_label(literal(text).c_str());
	status->redraw();
}

void BrowserWindow::go(const std::string &typed) {
	const std::string uri = web::address_of(typed, settings.search);
	if (uri.empty() || !current()) return;
	current()->take_focus();
	current()->load(uri);
}

void BrowserWindow::focus_address() {
	if (full) toggle_fullscreen(false);
	address->take_focus();
	address->insert_position(address->size(), 0);  // all selected
}

void BrowserWindow::set_zoom(double factor) {
	if (!current()) return;
	tabs[active].zoom = std::clamp(factor, 0.3, 3.0);
	current()->zoom(tabs[active].zoom);
	say(std::string(_("Zoom:")) + " " + std::to_string(std::lround(tabs[active].zoom * 100)) + " %");
}

void BrowserWindow::open_find() {
	if (full) return;
	find_bar->show();
	layout();
	find_input->take_focus();
	find_input->insert_position(find_input->size(), 0);
}

void BrowserWindow::close_find() {
	if (!find_bar->visible()) return;
	find_bar->hide();
	for (Tab &t : tabs) t.page->find("", true);
	layout();
	if (current()) current()->take_focus();
}

void BrowserWindow::find_next(bool forward) {
	if (!find_bar->visible()) {
		open_find();
		return;
	}
	if (current()) current()->find(find_input->value(), forward);
}

void BrowserWindow::toggle_fullscreen(bool on) {
	if (on == full) return;
	full = on;
	if (on) Fl_Double_Window::fullscreen();
	else fullscreen_off();
	layout();
	if (current()) current()->take_focus();
}

void BrowserWindow::fullscreen(web::Page &p, bool on) {
	if (&p == current()) toggle_fullscreen(on);
}

void BrowserWindow::bookmark_current() {
	web::Page *p = current();
	if (!p || p->uri().empty() || p->uri() == "about:blank") return;
	const bool had = bookmarks->has(p->uri());
	const bool ok = had ? bookmarks->remove(p->uri()) : bookmarks->add(p->uri(), p->title());
	changed(*p);
	say(!ok ? _("The bookmarks could not be saved.") : had ? _("Removed from the bookmarks") : _("Added to the bookmarks"));
}

// Ctrl and = or the + of the keypad zoom in too, like Ctrl and +
bool zoom_in_key() {
	return Fl::event_state(FL_CTRL) && (Fl::event_key() == '=' || Fl::event_key() == FL_KP + '+');
}

int BrowserWindow::handle(int event) {
	if (event == FL_KEYBOARD || event == FL_SHORTCUT) {
		const bool ctrl = Fl::event_state(FL_CTRL) != 0;
		if (ctrl && (Fl::event_key() == FL_Tab || Fl::event_key() == 0xfe20 /* Shift+Tab */)) {
			next_tab(Fl::event_shift() ? -1 : 1);
			return 1;
		}
		if (zoom_in_key()) {
			set_zoom(zoom_now() * 1.1);
			return 1;
		}
		if (Fl::event_key() == FL_Escape) {
			if (find_bar->visible()) close_find();
			else if (full) toggle_fullscreen(false);
			else if (Fl::focus() == address && current()) {
				current()->take_focus();
				changed(*current());
			} else if (current() && current()->loading())
				current()->stop();
			return 1;  // Escape never closes the browser
		}
	}
	return Fl_Double_Window::handle(event);
}

// ---- what a page asks ----

bool BrowserWindow::reserved_key() {
	if (Fl::event_key() == FL_Escape) return full || find_bar->visible() || (current() && current()->loading());
	if (Fl::event_state(FL_CTRL) && (Fl::event_key() == FL_Tab || Fl::event_key() == 0xfe20)) return true;
	if (zoom_in_key()) return true;
	return bar->menu()->test_shortcut() != nullptr;
}

// Dialogs are opened from the main loop, never from inside a callback of the engine
void later(std::function<void()> work) {
	auto *held = new std::function<void()>(std::move(work));
	Fl::add_timeout(0, [](void *data) {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()> *>(data));
		(*f)();
	}, held);
}

// The text of a page, cut so that it cannot make a dialog bigger than the screen
std::string page_text(const std::string &text) {
	std::string out = text.substr(0, 600);
	while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0x80) && out.size() < text.size()) out.pop_back();
	std::replace(out.begin(), out.end(), '\t', ' ');
	if (out.size() < text.size()) out += "...";
	return out;
}

std::string site_of(const web::Page &p) {
	const std::string uri = p.uri();
	const std::size_t start = uri.find("://");
	if (start == std::string::npos) return _("This page");
	return uri.substr(start + 3, uri.find('/', start + 3) - start - 3);
}

void BrowserWindow::alert(web::Page &p, std::string text, std::function<void()> done) {
	const std::string message = site_of(p) + ":\n\n" + page_text(text);
	later([message, done] {
		fl_message_title(_("Message of the page"));
		fl_message("%s", message.c_str());
		done();
	});
}

void BrowserWindow::confirm(web::Page &p, std::string text, std::function<void(bool)> done) {
	const std::string message = site_of(p) + ":\n\n" + page_text(text);
	later([message, done] {
		fl_message_title(_("Message of the page"));
		done(fl_choice("%s", _("Cancel"), _("OK"), nullptr, message.c_str()) == 1);
	});
}

void BrowserWindow::prompt(web::Page &p, std::string text, std::string value,
                           std::function<void(std::optional<std::string>)> done) {
	const std::string message = site_of(p) + ": " + page_text(text);
	later([message, value, done] {
		fl_message_title(_("Message of the page"));
		const char *answer = fl_input("%s", value.c_str(), message.c_str());
		done(answer ? std::optional<std::string>(answer) : std::nullopt);
	});
}

void BrowserWindow::permission(web::Page &p, web::Permission what, std::function<void(bool)> done) {
	const char *text = nullptr;
	switch (what) {
	case web::Permission::Location: text = _("wants to know where you are."); break;
	case web::Permission::Camera: text = _("wants to use the camera."); break;
	case web::Permission::Microphone: text = _("wants to use the microphone."); break;
	case web::Permission::Notifications: text = _("wants to show notifications."); break;
	case web::Permission::Other: break;
	}
	if (!text) {  // what we cannot explain is denied
		done(false);
		return;
	}
	const std::string message = site_of(p) + " " + text;
	later([message, done] {
		fl_message_title(_("Permission"));
		done(fl_choice("%s", _("Deny"), _("Allow"), nullptr, message.c_str()) == 1);
	});
}

void BrowserWindow::credentials(web::Page &, std::string where,
                                std::function<void(std::optional<std::pair<std::string, std::string>>)> done) {
	later([where, done] {
		const int W = 380, H = 150;
		Fl_Double_Window dialog(W, H, _("Sign in"));
		Fl_Box site(10, 8, W - 20, 24);
		site.align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
		const std::string label = literal(where);
		site.label(label.c_str());
		Fl_Input user(110, 38, W - 120, 26, _("User:"));
		Fl_Secret_Input password(110, 70, W - 120, 26, _("Password:"));
		Fl_Return_Button ok(W - 200, H - 38, 90, 28, _("OK"));
		Fl_Button cancel(W - 100, H - 38, 90, 28, _("Cancel"));
		dialog.end();
		user.take_focus();
		if (run_dialog(dialog, ok, cancel))
			done(std::make_pair(std::string(user.value()), std::string(password.value())));
		else
			done(std::nullopt);
	});
}

void BrowserWindow::choose_files(web::Page &, bool many, std::function<void(std::vector<std::string>)> done) {
	later([many, done] {
		Fl_Native_File_Chooser fc;
		fc.title(_("Choose a file"));
		fc.type(many ? Fl_Native_File_Chooser::BROWSE_MULTI_FILE : Fl_Native_File_Chooser::BROWSE_FILE);
		std::vector<std::string> files;
		if (fc.show() == 0) {
			if (many)
				for (int i = 0; i < fc.count(); i++) files.push_back(fc.filename(i));
			else
				files.push_back(fc.filename());
		}
		done(files);
	});
}

void BrowserWindow::menu(web::Page &, std::vector<web::Choice> entries, int x, int y,
                         std::function<void(std::optional<int>)> done) {
	later([entries = std::move(entries), x, y, done] {
		std::vector<std::string> labels;
		std::vector<Fl_Menu_Item> items;
		std::vector<int> ids;
		labels.reserve(entries.size());
		for (const web::Choice &c : entries) {
			if (c.separator) {
				if (!items.empty()) items.back().flags |= FL_MENU_DIVIDER;
				continue;
			}
			labels.push_back(literal(c.label.empty() ? " " : c.label.substr(0, 120)));
			Fl_Menu_Item item = {labels.back().c_str()};
			if (!c.enabled) item.flags |= FL_MENU_INACTIVE;
			if (c.chosen) item.flags |= FL_MENU_TOGGLE | FL_MENU_VALUE;
			items.push_back(item);
			ids.push_back(c.id);
		}
		if (items.empty()) {
			done(std::nullopt);
			return;
		}
		items.push_back({nullptr});
		const Fl_Menu_Item *picked = items[0].popup(x, y);
		if (picked) done(ids[std::size_t(picked - items.data())]);
		else done(std::nullopt);
	});
}

web::Page *BrowserWindow::open_tab(web::Page &opener, bool foreground) {
	return add_tab("", foreground, &opener);
}

void BrowserWindow::close_tab(web::Page &p) {
	// the page is in the middle of a callback: removed from the main loop
	web::Page *gone = &p;
	later([this, gone] {
		if (index_of(*gone) < tabs.size()) remove_tab(*gone);
	});
}

// Inside the download folder, never over an existing file
std::string BrowserWindow::download_to(const std::string &suggested) {
	const fs::path dir = settings.download_dir.empty() ? default_download_dir() : settings.download_dir;
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::string name = fs::path(suggested).filename().string();
	while (!name.empty() && name.front() == '.') name.erase(0, 1);
	if (name.empty()) name = _("download");
	const std::string stem = fs::path(name).stem().string(), ext = fs::path(name).extension().string();
	fs::path out = dir / name;
	for (int i = 2; i < 1000 && fs::exists(out, ec); i++) out = dir / (stem + "-" + std::to_string(i) + ext);
	return fs::exists(out, ec) ? "" : out.string();
}

void BrowserWindow::download_state(const std::string &path, double fraction, bool finished, const std::string &error) {
	const std::string name = fs::path(path).filename().string();
	if (!error.empty())
		say(std::string(_("Download failed:")) + " " + name + ": " + error);
	else if (finished)
		say(std::string(_("Downloaded:")) + " " + path);
	else
		say(std::string(_("Downloading")) + " " + name + " " + std::to_string(std::lround(fraction * 100)) + " %");
	downloading = finished || !error.empty() ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-web");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc && std::strcmp(argv[first], "--help") == 0) {
		std::printf(_("Usage: ede-web [ADDRESS or FILE]...\n\nThe web browser of EDE.\n"));
		return 0;
	}
	load_settings();
	const std::string data = xdg("XDG_DATA_HOME", "/.local/share") + "/ede/web";
	bookmarks = std::make_unique<web::Bookmarks>(data + "/bookmarks.tsv");
	history = std::make_unique<web::History>(data + "/history.tsv", std::size_t(settings.history_size));

	fl_open_display();
	std::string error;
	engine = web::start_engine({data, xdg("XDG_CACHE_HOME", "/.cache") + "/ede/web"}, error);
	if (!engine) {
		fl_message_title(_("Web Browser"));
		fl_alert("%s\n\n%s", _("The web engine (WPE WebKit) cannot start."), error.c_str());
		return 1;
	}

	auto window = std::make_unique<BrowserWindow>(1024, 720);
	main_window = window.get();
	window->show(1, argv);

	std::error_code ec;
	for (int i = first; i < argc; i++) {
		const bool file = argv[i][0] != '/' && fs::exists(argv[i], ec);
		const std::string uri =
		    web::address_of(file ? fs::absolute(argv[i], ec).string() : std::string(argv[i]), settings.search);
		window->add_tab(uri, i == first, nullptr);
	}
	if (window->tabs.empty()) {
		window->add_tab(settings.homepage, true, nullptr);
		if (settings.homepage == "about:blank") window->focus_address();
	}

	Fl::run();
	history->save();
	window.reset();  // the pages go before the engine
	engine.reset();
	return 0;
}
