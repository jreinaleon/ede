// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-docview: the document viewer of EDE (PDF, through poppler).

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Tree.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>
#include <edelib/Util.h>
#include <edelib/Window.h>

#include "document.h"
#include "layout.h"
#include "view.h"

extern char **environ;

namespace {

constexpr int WIDTH = 760, HEIGHT = 640, MENU_H = 25, BAR_H = 32, SIDE_W = 220;
constexpr size_t MAX_HEADINGS = 20000;  // a safeguard for the outline

struct Position {
	double offset;
};

edelib::Window *win;
Fl_Menu_Bar *menu;
Fl_Group *toolbar, *findbar;
DocView *view;
Fl_Tree *tree;
Fl_Button *outline_button, *prev_button, *next_button, *out_button, *in_button, *width_button;
Fl_Int_Input *page_input;
Fl_Box *count_box, *zoom_box, *find_status;
Fl_Input *find_input;

std::unique_ptr<docv::Document> document;
std::string file_path;
std::vector<std::pair<int, double>> headings;  // page and top of every line of the outline
std::vector<Position> history;
bool side_open = false;

// search
std::string query;
int find_page = -1, find_index = -1;  // the current match
int scan_page = 0, scan_left = 0, scan_step = 1;

// printing
pid_t print_pid = -1;

// ---- what is on screen ----

// FLTK labels read '@' as a symbol
std::string label_text(const std::string &text) {
	std::string ret;
	for (char c : text) {
		ret += c;
		if (c == '@') ret += '@';
	}
	return ret;
}

std::string file_name() {
	const size_t slash = file_path.rfind('/');
	return slash == std::string::npos ? file_path : file_path.substr(slash + 1);
}

void update() {
	const bool open = document != nullptr;
	const int page = open ? view->page() : 0, pages = open ? document->pages() : 0;
	if (Fl::focus() != page_input) page_input->value(open ? std::to_string(page + 1).c_str() : "");
	count_box->copy_label(open ? ("/ " + std::to_string(pages)).c_str() : "");
	zoom_box->copy_label(open ? (std::to_string(static_cast<int>(view->zoom() * 100 + 0.5)) + " %").c_str() : "");
	auto enable = [](Fl_Widget *w, bool on) {
		if (on) w->activate();
		else w->deactivate();
	};
	enable(prev_button, open && page > 0);
	enable(next_button, open && page + 1 < pages);
	enable(page_input, open);
	enable(out_button, open);
	enable(in_button, open);
	enable(width_button, open);
	enable(outline_button, !headings.empty());
}

void layout_window() {
	const int top = MENU_H + BAR_H;
	const int bottom = findbar->visible() ? BAR_H : 0;
	const int side = side_open ? SIDE_W : 0;
	const int height = std::max(1, win->h() - top - bottom);
	if (side_open) {
		tree->resize(0, top, SIDE_W, height);
		tree->show();
	} else {
		tree->hide();
	}
	view->resize(side, top, std::max(1, win->w() - side), height);
	findbar->position(0, win->h() - BAR_H);
	win->redraw();
}

// A window whose pieces are placed by layout_window()
class MainWindow : public edelib::Window {
public:
	MainWindow(int W, int H) : edelib::Window(W, H) {}
	void resize(int X, int Y, int W, int H) override;
	int handle(int event) override;
};

// A text field that leaves the function keys to the menu (F3, F9...): Fl_Input takes them
template <class Base> class Field : public Base {
public:
	using Base::Base;
	int handle(int event) override {
		if (event == FL_KEYBOARD && Fl::event_key() > FL_F && Fl::event_key() <= FL_F_Last) return 0;
		return Base::handle(event);
	}
};

// ---- search ----

void find_step(void *);

void stop_search() { Fl::remove_timeout(find_step); }

void show_match(int page, int index) {
	find_page = page;
	find_index = index;
	const auto &found = view->matches(page);
	view->set_current(page, index);
	view->reveal(page, found[index]);
	char text[160];
	std::snprintf(text, sizeof(text), _("Page %d: match %d of %d"), page + 1, index + 1,
	              static_cast<int>(found.size()));
	find_status->copy_label(text);
}

// One page each time, so that the window answers while a long document is searched
void find_step(void *) {
	if (!document || query.empty()) return;
	if (scan_left <= 0) {
		find_status->copy_label(_("Not found"));
		return;
	}
	const int page = scan_page;
	const int matches = static_cast<int>(view->matches(page).size());
	scan_left--;
	scan_page = (scan_page + scan_step + document->pages()) % document->pages();
	if (matches > 0) {
		show_match(page, scan_step > 0 ? 0 : matches - 1);
		return;
	}
	Fl::add_timeout(0.0, find_step);
}

void find(int direction) {
	if (!document) return;
	stop_search();
	const std::string text = find_input->value();
	const bool fresh = text != query;
	if (fresh) {
		query = text;
		view->set_query(query);
		find_page = -1;
	}
	if (query.empty()) {
		find_status->copy_label("");
		return;
	}
	const int pages = document->pages();
	if (find_page >= 0) {
		const int next = find_index + direction;
		if (next >= 0 && next < static_cast<int>(view->matches(find_page).size())) {
			show_match(find_page, next);
			return;
		}
		scan_page = (find_page + direction + pages) % pages;
	} else {
		scan_page = view->page();
	}
	scan_step = direction;
	scan_left = pages;
	find_status->copy_label(_("Searching..."));
	Fl::add_timeout(0.0, find_step);
}

void show_find(bool on) {
	if (on && !document) return;
	if (on) {
		findbar->show();
		layout_window();
		find_input->take_focus();
		find_input->insert_position(find_input->size(), 0);
	} else {
		stop_search();
		findbar->hide();
		query.clear();
		view->set_query("");
		find_status->copy_label("");
		layout_window();
		view->take_focus();
	}
}

// ---- outline ----

void add_headings(Fl_Tree_Item *parent, const std::vector<docv::Heading> &list) {
	for (const docv::Heading &h : list) {
		if (headings.size() >= MAX_HEADINGS) return;
		Fl_Tree_Item *item = tree->add(parent, h.title.c_str());
		headings.emplace_back(h.page, h.top);
		item->user_data(reinterpret_cast<void *>(headings.size()));
		add_headings(item, h.children);
		if (item->has_children() && item->depth() >= 1) item->close();
	}
}

void fill_outline() {
	tree->clear();
	headings.clear();
	if (!document) return;
	tree->add("x");  // makes the root, which is not shown
	tree->clear_children(tree->root());
	add_headings(tree->root(), document->outline());
}

void remember_place() {
	if (history.size() > 100) history.erase(history.begin());
	history.push_back({view->offset()});
}

void tree_cb(Fl_Widget *, void *) {
	if (tree->callback_reason() != FL_TREE_REASON_SELECTED && tree->callback_reason() != FL_TREE_REASON_RESELECTED)
		return;
	Fl_Tree_Item *item = tree->callback_item();
	if (!item) return;
	const size_t n = reinterpret_cast<size_t>(item->user_data());
	if (n == 0 || n > headings.size() || headings[n - 1].first < 0) return;
	remember_place();
	view->go_to(headings[n - 1].first, headings[n - 1].second);
}

// ---- opening ----

bool ask_password(const char *prompt, std::string &password) {
	const char *typed = fl_password("%s", "", prompt);
	if (!typed) return false;
	password = typed;
	return true;
}

// 'quiet': keep what is shown if the file cannot be read (reload while it is being written)
void open_file(const std::string &path, bool reload = false) {
	std::unique_ptr<docv::Document> next;
	std::string password, message;
	docv::Status status = docv::Document::open(path, password, next, message);
	const char *prompt = _("This document needs a password:");
	while (status == docv::Status::NEEDS_PASSWORD) {
		if (!ask_password(prompt, password)) return;
		status = docv::Document::open(path, password, next, message);
		prompt = _("Wrong password. Try again:");
	}
	if (status != docv::Status::OK) {
		edelib::alert(_("Can't open the document %s\n%s"), path.c_str(), message.c_str());
		return;
	}
	const int page = reload ? view->page() : 0;
	stop_search();
	if (findbar->visible()) show_find(false);
	view->set_document(nullptr);
	document = std::move(next);
	std::error_code ec;
	file_path = std::filesystem::absolute(path, ec).string();
	if (ec) file_path = path;
	history.clear();
	fill_outline();
	if (headings.empty()) side_open = false;
	layout_window();
	view->set_document(document.get());
	if (reload) view->go_to(page);
	const std::string name = document->title().empty() ? file_name() : document->title();
	win->copy_label((name + " - " + _("Document Viewer")).c_str());
	view->take_focus();
	update();
}

void open_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Open a document"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	const std::string filter = std::string(_("PDF documents")) + "\t*.{pdf,PDF}\n";
	fc.filter(filter.c_str());
	const size_t slash = file_path.rfind('/');
	if (slash != std::string::npos) fc.directory(file_path.substr(0, slash + 1).c_str());
	if (fc.show() != 0) return;
	open_file(fc.filename());
}

// The path of a dropped or given address: a plain path, or a local file:// URI
std::string local_path(std::string text) {
	while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
	const size_t line = text.find_first_of("\r\n");
	if (line != std::string::npos) text.erase(line);
	if (text.rfind("file://", 0) != 0) return text;
	text.erase(0, 7);
	const size_t slash = text.find('/');
	if (slash == std::string::npos) return {};
	text.erase(0, slash);
	auto hex = [](char c) {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	std::string ret;
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0) {
			ret += static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2]));
			i += 2;
		} else {
			ret += text[i];
		}
	}
	return ret;
}

// ---- links and clipboard ----

void follow(const docv::Link &link) {
	if (link.page >= 0) {
		remember_place();
		view->go_to(link.page, link.top);
		return;
	}
	const std::string &uri = link.uri;
	const bool web = uri.rfind("http://", 0) == 0 || uri.rfind("https://", 0) == 0;
	const bool mail = uri.rfind("mailto:", 0) == 0;
	const std::string shown = docv::printable(uri.c_str());
	// nothing else is opened: a document must not start programs or read files
	if (!web && !mail) {
		edelib::message(_("This link is not opened:\n%s"), shown.c_str());
		return;
	}
	if (edelib::file_path("ede-launch").empty()) {
		Fl::copy(uri.c_str(), static_cast<int>(uri.size()), 1);
		edelib::message(_("The address was copied to the clipboard:\n%s"), shown.c_str());
		return;
	}
	if (!edelib::ask(_("Open this address?\n%s"), shown.c_str())) return;
	edelib::run_async("ede-launch --launch %s %s", mail ? "mail" : "browser",
	                  edelib::shell_quote(uri.c_str()).c_str());
}

// the selection can be pasted with the middle button, and with Copy anywhere
void copy_selection(int clipboard) {
	const std::string text = view->selected_text();
	if (!text.empty()) Fl::copy(text.c_str(), static_cast<int>(text.size()), clipboard);
}

// ---- printing ----

void print_poll(void *) {
	int status = 0;
	const pid_t got = waitpid(print_pid, &status, WNOHANG);
	if (got == 0) {
		Fl::repeat_timeout(0.2, print_poll);
		return;
	}
	print_pid = -1;
	if (got > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0)
		edelib::message(_("The document was sent to the printer."));
	else
		edelib::alert(_("Can't print. Check that a printer is set up."));
}

void print_cb(Fl_Widget *, void *) {
	if (!document || print_pid > 0) return;
	if (edelib::file_path("lp").empty()) {
		edelib::alert(_("Printing needs the program lp (cups-client), which is not installed."));
		return;
	}
	const char *typed = fl_input("%s", "", _("Pages to print, for example 1-3,5 (empty: all):"));
	if (!typed) return;
	std::string ranges;
	for (const char *c = typed; *c; c++)
		if (*c != ' ') ranges += *c;
	if (!ranges.empty() && !docv::valid_page_ranges(ranges, document->pages())) {
		edelib::alert(_("These are not pages of this document."));
		return;
	}
	// no shell: the path is one argument, whatever it holds
	std::vector<std::string> args = {"lp"};
	if (!ranges.empty()) {
		args.push_back("-P");
		args.push_back(ranges);
	}
	args.push_back("--");
	args.push_back(file_path);
	std::vector<char *> argv;
	for (std::string &a : args) argv.push_back(a.data());
	argv.push_back(nullptr);
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
	const int error = posix_spawnp(&print_pid, "lp", &actions, nullptr, argv.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	if (error != 0) {
		print_pid = -1;
		edelib::alert(_("Can't print. Check that a printer is set up."));
		return;
	}
	Fl::add_timeout(0.2, print_poll);
}

// ---- menu ----

void reload_cb(Fl_Widget *, void *) {
	if (document) open_file(std::string(file_path), true);
}

void properties_cb(Fl_Widget *, void *) {
	if (!document) return;
	std::string text = std::string(_("File:")) + " " + file_path + "\n" + _("Pages:") + " " +
	                   std::to_string(document->pages()) + "\n";
	char size[64];
	const docv::Size s = document->size(view->page());
	std::snprintf(size, sizeof(size), "%.0f x %.0f mm", s.w * 25.4 / 72, s.h * 25.4 / 72);
	text += std::string(_("Page size:")) + " " + size + "\n";
	for (const auto &[key, value] : document->properties()) {
		const char *name = key == "title"      ? _("Title:")
		                   : key == "author"   ? _("Author:")
		                   : key == "subject"  ? _("Subject:")
		                   : key == "keywords" ? _("Keywords:")
		                   : key == "creator"  ? _("Created with:")
		                                       : _("PDF made by:");
		text += std::string(name) + " " + value.substr(0, 300) + "\n";
	}
	edelib::message("%s", label_text(text).c_str());
}

void quit_cb(Fl_Widget *, void *) { win->hide(); }
void copy_cb(Fl_Widget *, void *) {
	if (Fl::focus() == find_input) find_input->copy(1);
	else copy_selection(1);
}
void select_all_cb(Fl_Widget *, void *) { view->select_all(); }
void find_cb(Fl_Widget *, void *) { show_find(true); }
void find_next_cb(Fl_Widget *, void *) {
	if (!findbar->visible()) show_find(true);
	else find(1);
}
void find_prev_cb(Fl_Widget *, void *) {
	if (!findbar->visible()) show_find(true);
	else find(-1);
}
void find_close_cb(Fl_Widget *, void *) { show_find(false); }
void find_input_cb(Fl_Widget *, void *) { find(1); }

void side_cb(Fl_Widget *, void *) {
	if (headings.empty()) return;
	side_open = !side_open;
	layout_window();
}
void fit_width_cb(Fl_Widget *, void *) { view->set_zoom(Zoom::WIDTH); }
void fit_page_cb(Fl_Widget *, void *) {
	view->set_zoom(Zoom::PAGE);
	view->go_to(view->page());
}
void actual_cb(Fl_Widget *, void *) { view->set_zoom(Zoom::FIXED, 1); }
void zoom_in_cb(Fl_Widget *, void *) { view->zoom_step(1); }
void zoom_out_cb(Fl_Widget *, void *) { view->zoom_step(-1); }
void rotate_left_cb(Fl_Widget *, void *) { view->rotate(-1); }
void rotate_right_cb(Fl_Widget *, void *) { view->rotate(1); }
void fullscreen_cb(Fl_Widget *, void *) {
	if (win->fullscreen_active()) win->fullscreen_off();
	else win->fullscreen();
}
void prev_cb(Fl_Widget *, void *) { view->go_to(view->page() - 1); }
void next_cb(Fl_Widget *, void *) { view->go_to(view->page() + 1); }
void first_cb(Fl_Widget *, void *) { view->go_to(0); }
void last_cb(Fl_Widget *, void *) {
	if (document) view->go_to(document->pages() - 1);
}
void goto_cb(Fl_Widget *, void *) {
	if (!document) return;
	page_input->take_focus();
	page_input->insert_position(page_input->size(), 0);
}
void back_cb(Fl_Widget *, void *) {
	if (history.empty()) return;
	const Position p = history.back();
	history.pop_back();
	view->set_offset(p.offset);
}
void page_input_cb(Fl_Widget *, void *) {
	const int page = std::atoi(page_input->value());
	view->take_focus();
	if (document && page >= 1) view->go_to(page - 1);
	update();
}

Fl_Menu_Item items[] = {
	{N_("&File"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Open..."), FL_CTRL + 'o', open_cb},
	{N_("&Reload"), FL_F + 5, reload_cb},
	{N_("&Print..."), FL_CTRL + 'p', print_cb},
	{N_("P&roperties"), FL_ALT + FL_Enter, properties_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Quit"), FL_CTRL + 'q', quit_cb},
	{nullptr},
	{N_("&Edit"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Copy"), FL_CTRL + 'c', copy_cb},
	{N_("Select &all"), FL_CTRL + 'a', select_all_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Find..."), FL_CTRL + 'f', find_cb},
	{N_("Find &next"), FL_F + 3, find_next_cb},
	{N_("Find pre&vious"), FL_SHIFT + FL_F + 3, find_prev_cb},
	{nullptr},
	{N_("&View"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Outline"), FL_F + 9, side_cb, nullptr, FL_MENU_DIVIDER},
	{N_("Fit &width"), FL_CTRL + '2', fit_width_cb},
	{N_("Fit &page"), FL_CTRL + '1', fit_page_cb},
	{N_("&Actual size"), FL_CTRL + '0', actual_cb},
	{N_("Zoom &in"), FL_CTRL + '+', zoom_in_cb},
	{N_("Zoom ou&t"), FL_CTRL + '-', zoom_out_cb, nullptr, FL_MENU_DIVIDER},
	{N_("Rotate &left"), FL_CTRL + FL_Left, rotate_left_cb},
	{N_("Rotate &right"), FL_CTRL + FL_Right, rotate_right_cb, nullptr, FL_MENU_DIVIDER},
	{N_("F&ull screen"), FL_F + 11, fullscreen_cb},
	{nullptr},
	{N_("&Go"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Previous page"), FL_CTRL + FL_Page_Up, prev_cb},
	{N_("&Next page"), FL_CTRL + FL_Page_Down, next_cb},
	{N_("&First page"), FL_CTRL + FL_Home, first_cb},
	{N_("&Last page"), FL_CTRL + FL_End, last_cb},
	{N_("&Go to page..."), FL_CTRL + 'g', goto_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Back"), FL_ALT + FL_Left, back_cb},
	{nullptr},
	{nullptr}
};

void MainWindow::resize(int X, int Y, int W, int H) {
	const bool same = W == w() && H == h();
	edelib::Window::resize(X, Y, W, H);
	if (!same && view) {
		menu->resize(0, 0, W, MENU_H);
		toolbar->resize(0, MENU_H, W, BAR_H);
		findbar->size(W, BAR_H);
		layout_window();
	}
}

int MainWindow::handle(int event) {
	switch (event) {
	case FL_DND_ENTER:
	case FL_DND_DRAG:
	case FL_DND_LEAVE:
	case FL_DND_RELEASE:
		return 1;
	case FL_PASTE: {
		const std::string path = local_path(std::string(Fl::event_text(), Fl::event_length()));
		if (!path.empty()) open_file(path);
		return 1;
	}
	case FL_KEYBOARD:
	case FL_SHORTCUT:
		if (Fl::event_key() == FL_Escape) {
			if (findbar->visible()) show_find(false);
			else if (fullscreen_active()) fullscreen_off();
			else view->clear_selection();
			return 1;  // Escape does not close the window
		}
		if (Fl::event_state(FL_CTRL) && (Fl::event_key() == '=' || Fl::event_key() == FL_KP + '+')) {
			view->zoom_step(1);
			return 1;
		}
		break;
	default: break;
	}
	return edelib::Window::handle(event);
}

Fl_Button *tool(int &x, int w, const char *label, const char *tip, Fl_Callback *callback) {
	auto *b = new Fl_Button(x, MENU_H + 3, w, BAR_H - 6, label);
	b->tooltip(tip);
	b->callback(callback);
	b->visible_focus(0);
	x += w + 2;
	return b;
}

void make_window() {
	auto *w = new MainWindow(WIDTH, HEIGHT);
	win = w;
	win->copy_label(_("Document Viewer"));

	menu = new Fl_Menu_Bar(0, 0, WIDTH, MENU_H);
	ede_translate_menu(items);
	menu->menu(items);

	toolbar = new Fl_Group(0, MENU_H, WIDTH, BAR_H);
	int x = 4;
	tool(x, 60, _("Open"), _("Open a document"), open_cb);
	outline_button = tool(x, 70, _("Outline"), _("Show or hide the outline"), side_cb);
	x += 10;
	prev_button = tool(x, 28, "@<", _("Previous page"), prev_cb);
	page_input = new Field<Fl_Int_Input>(x, MENU_H + 3, 48, BAR_H - 6);
	page_input->tooltip(_("Page"));
	page_input->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	page_input->callback(page_input_cb);
	x += 50;
	count_box = new Fl_Box(x, MENU_H + 3, 56, BAR_H - 6);
	count_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	x += 58;
	next_button = tool(x, 28, "@>", _("Next page"), next_cb);
	x += 10;
	out_button = tool(x, 28, "-", _("Zoom out"), zoom_out_cb);
	zoom_box = new Fl_Box(x, MENU_H + 3, 56, BAR_H - 6);
	x += 58;
	in_button = tool(x, 28, "+", _("Zoom in"), zoom_in_cb);
	width_button = tool(x, 90, _("Fit width"), _("Fit the page to the width of the window"), fit_width_cb);
	auto *space = new Fl_Box(x, MENU_H + 3, std::max(1, WIDTH - x), BAR_H - 6);
	toolbar->resizable(space);
	toolbar->end();

	tree = new Fl_Tree(0, MENU_H + BAR_H, SIDE_W, HEIGHT - MENU_H - BAR_H);
	tree->showroot(0);
	tree->callback(tree_cb);
	tree->when(FL_WHEN_CHANGED);
	tree->hide();
	tree->end();

	view = new DocView(0, MENU_H + BAR_H, WIDTH, HEIGHT - MENU_H - BAR_H);
	view->set_message(_("Open a document with Ctrl+O, or drop a file here."));
	view->on_change = update;
	view->on_link = follow;
	view->on_selected = [] { copy_selection(0); };

	findbar = new Fl_Group(0, HEIGHT - BAR_H, WIDTH, BAR_H);
	const int fy = HEIGHT - BAR_H + 3;
	find_input = new Field<Fl_Input>(60, fy, 220, BAR_H - 6, _("Find:"));
	find_input->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	find_input->callback(find_input_cb);
	auto *up = new Fl_Button(284, fy, 28, BAR_H - 6, "@8>");
	up->tooltip(_("Previous match"));
	up->callback(find_prev_cb);
	auto *down = new Fl_Button(314, fy, 28, BAR_H - 6, "@2>");
	down->tooltip(_("Next match"));
	down->callback(find_next_cb);
	find_status = new Fl_Box(350, fy, WIDTH - 350 - 40, BAR_H - 6);
	find_status->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	auto *close = new Fl_Button(WIDTH - 34, fy, 28, BAR_H - 6, "X");
	close->tooltip(_("Close the search"));
	close->callback(find_close_cb);
	findbar->resizable(find_status);
	findbar->end();
	findbar->hide();

	win->end();
	win->size_range(520, 300);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-docview");

	std::string path;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--help") == 0) {
			std::printf("%s", _("Usage: ede-docview [FILE]\n\nShows a PDF document.\n"));
			return 0;
		}
		if (path.empty()) path = local_path(argv[i]);
	}

	make_window();
	update();
	win->show();
	view->take_focus();
	if (!path.empty()) open_file(path);
	return Fl::run();
}
