// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-terminal: a window with a terminal in each tab. The terminal itself is edeterm::Terminal
// (base/ede-term-core).

#include <edelib/Nls.h>
#include <config.h>

#include "TabBar.h"
#include "Terminal.h"

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Spinner.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Window.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using edeterm::Settings;
using edeterm::Terminal;

namespace {

constexpr int MENU_H = 25;

struct Options {
	std::vector<std::string> command;
	std::string directory, title;
	bool hold = false;
};

struct Tab {
	Terminal *term = nullptr;
	std::string fixed_title;  // from --title
	bool hold = false, ended = false;
};

edelib::Window *win;
TabBar *tabs_bar;
Fl_Group *area;
std::vector<std::unique_ptr<Tab>> tabs;
int current = 0;

std::string plain(const std::string &text) {
	std::string out;
	for (char c : text) {
		if (c == '@') out += '@';
		out += c;
	}
	return out;
}

std::string title_of(const Tab &tab) {
	std::string t = tab.fixed_title;
	if (t.empty()) t = tab.term->title();
	if (t.empty()) {
		const std::string dir = tab.term->cwd();
		const char *home = std::getenv("HOME");
		if (home && dir == home) t = "~";
		else if (!dir.empty()) t = std::filesystem::path(dir).filename().string();
		if (t.empty()) t = dir.empty() ? _("Terminal") : dir;
	}
	if (tab.ended) t += std::string(" ") + _("(ended)");
	return t;
}

Tab *current_tab() { return current >= 0 && current < int(tabs.size()) ? tabs[current].get() : nullptr; }

void refresh_titles() {
	std::vector<std::string> titles;
	for (const auto &t : tabs) titles.push_back(title_of(*t));
	tabs_bar->set(titles, current);
	if (current_tab()) {
		const std::string &t = titles[current];
		if (!win->label() || t != win->label()) win->copy_label(t.c_str());
	}
}

void title_timer(void *) {
	refresh_titles();
	Fl::repeat_timeout(0.5, title_timer);
}

void choose(int i) {
	if (tabs.empty()) return;
	current = std::clamp(i, 0, int(tabs.size()) - 1);
	for (int k = 0; k < int(tabs.size()); k++) {
		if (k == current) tabs[k]->term->show();
		else tabs[k]->term->hide();
	}
	Terminal *t = tabs[current]->term;
	t->resize(area->x(), area->y(), area->w(), area->h());
	t->take_focus();
	refresh_titles();
}

void move_tab(int from, int to) {
	const int n = int(tabs.size());
	if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
	if (from < to) std::rotate(tabs.begin() + from, tabs.begin() + from + 1, tabs.begin() + to + 1);
	else std::rotate(tabs.begin() + to, tabs.begin() + from, tabs.begin() + from + 1);
	choose(to);
}

void quit() {
	Fl::remove_timeout(title_timer);
	win->hide();
}

void drop_tab(const Tab *tab) {
	const auto it = std::find_if(tabs.begin(), tabs.end(), [&](const auto &t) { return t.get() == tab; });
	if (it == tabs.end()) return;
	const int at = int(it - tabs.begin());
	Terminal *term = (*it)->term;
	term->on_exit = nullptr;
	term->on_title = nullptr;
	term->stop();
	term->hide();
	area->remove(term);
	Fl::delete_widget(term);
	tabs.erase(it);
	if (tabs.empty()) return quit();
	if (at < current) current--;
	choose(current);
}

void close_tab(int i) {
	if (i < 0 || i >= int(tabs.size())) return;
	const std::string program = tabs[i]->term->foreground();
	if (!program.empty() && !edelib::ask(_("%s is still running. Close the tab?"), plain(program).c_str()))
		return;
	// the question ran the event loop: the tab may have moved or gone
	drop_tab(i < int(tabs.size()) ? tabs[i].get() : nullptr);
}

void new_tab(const Options &options) {
	auto tab = std::make_unique<Tab>();
	area->begin();
	tab->term = new Terminal(area->x(), area->y(), area->w(), area->h());
	area->end();
	tab->fixed_title = options.title;
	tab->hold = options.hold;
	Tab *p = tab.get();
	tab->term->on_title = [] { refresh_titles(); };
	tab->term->on_exit = [p](int status) {
		// a program that could not be run leaves its message on the screen
		if (!p->hold && status != 126 && status != 127) return drop_tab(p);
		p->ended = true;
		p->term->print(std::string("\r\n[") + _("The program ended with status") + " " +
		               std::to_string(status) + "]\r\n");
		refresh_titles();
	};

	std::string dir = options.directory;
	if (dir.empty() && current_tab()) dir = current_tab()->term->cwd();
	const int at = tabs.empty() ? 0 : current + 1;
	tabs.insert(tabs.begin() + at, std::move(tab));
	choose(at);
	p->term->start(options.command, dir);
	refresh_titles();
}

void new_tab_cb(Fl_Widget *, void *) { new_tab({}); }
void new_window_cb(Fl_Widget *, void *) {
	std::string dir = current_tab() ? current_tab()->term->cwd() : std::string();
	char self[PATH_MAX];
	const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
	if (n <= 0) return;
	self[n] = 0;
	// forked twice: nobody has to collect the new window
	const pid_t pid = fork();
	if (pid == 0) {
		if (fork() == 0) {
			setsid();
			closefrom(3);
			if (!dir.empty() && chdir(dir.c_str()) != 0) {
			}
			execl(self, "ede-terminal", static_cast<char *>(nullptr));
		}
		_exit(0);
	}
	if (pid < 0) edelib::alert(_("Can't open a new window."));
	else waitpid(pid, nullptr, 0);
}
void close_tab_cb(Fl_Widget *, void *) { close_tab(current); }

void quit_cb(Fl_Widget *, void *) {
	// Escape belongs to the programs in the terminal
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
	const bool busy = std::ranges::any_of(tabs, [](const auto &t) { return !t->term->foreground().empty(); });
	if (busy && !edelib::ask(_("Programs are still running in the terminal. Close it?"))) return;
	quit();
}

void copy_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->copy(); }
void paste_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->paste(); }
void select_all_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->select_all(); }
void clear_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->clear_scrollback(); }
void bigger_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->zoom(1); }
void smaller_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->zoom(-1); }
void normal_cb(Fl_Widget *, void *) { if (current_tab()) current_tab()->term->zoom(0); }
void previous_cb(Fl_Widget *, void *) { choose(current ? current - 1 : int(tabs.size()) - 1); }
void next_cb(Fl_Widget *, void *) { choose(current + 1 < int(tabs.size()) ? current + 1 : 0); }
void left_cb(Fl_Widget *, void *) { move_tab(current, current - 1); }
void right_cb(Fl_Widget *, void *) { move_tab(current, current + 1); }

void preferences_cb(Fl_Widget *, void *) {
	const Settings now = edeterm::load_settings();
	const auto families = edeterm::monospace_families();
	const auto schemes = edeterm::load_schemes(edeterm::scheme_dirs());

	edelib::Window dialog(380, 188, _("Terminal preferences"));
	Fl_Choice font(130, 12, 236, 25, _("Font:"));
	Fl_Spinner size(130, 46, 80, 25, _("Size:"));
	Fl_Choice scheme(130, 80, 236, 25, _("Colours:"));
	Fl_Spinner lines(130, 114, 100, 25, _("Lines kept:"));
	Fl_Button cancel(178, 152, 90, 25, _("&Cancel"));
	Fl_Return_Button ok(276, 152, 90, 25, _("&OK"));
	dialog.end();

	std::vector<std::string> fonts = {"monospace"};
	for (const auto &f : families)
		if (f != "monospace") fonts.push_back(f);
	if (std::ranges::find(fonts, now.font) == fonts.end()) fonts.push_back(now.font);
	for (int i = 0; i < int(fonts.size()); i++) {
		font.add("x");
		font.replace(i, fonts[i].c_str());  // add() would read '/' and '&' of the name
		if (fonts[i] == now.font) font.value(i);
	}
	for (int i = 0; i < int(schemes.size()); i++) {
		scheme.add("x");
		scheme.replace(i, schemes[i].name.c_str());
		if (schemes[i].id == now.scheme) scheme.value(i);
	}
	size.range(Settings::MIN_SIZE, Settings::MAX_SIZE);
	size.value(now.font_size);
	lines.range(0, Settings::MAX_SCROLLBACK);
	lines.step(1000);
	lines.value(now.scrollback);

	bool accepted = false;
	ok.callback([](Fl_Widget *w, void *flag) {
		*static_cast<bool *>(flag) = true;
		w->window()->hide();
	}, &accepted);
	cancel.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	dialog.set_modal();
	dialog.show();
	while (dialog.shown()) Fl::wait();
	if (!accepted) return;

	Settings s = now;
	if (font.value() >= 0) s.font = fonts[font.value()];
	s.font_size = int(size.value());
	if (scheme.value() >= 0) s.scheme = schemes[scheme.value()].id;
	s.scrollback = int(lines.value());
	for (const auto &t : tabs) t->term->apply_settings(s);
	std::string error;
	if (!edeterm::save_settings(s, error))
		edelib::alert(_("The preferences are not saved: %s"), plain(error).c_str());
	if (current_tab()) current_tab()->term->take_focus();
}

Fl_Menu_Item menu[] = {
	{N_("&Terminal"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&New tab"), FL_CTRL + FL_SHIFT + 't', new_tab_cb},
	{N_("New &window"), FL_CTRL + FL_SHIFT + 'n', new_window_cb},
	{N_("&Close tab"), FL_CTRL + FL_SHIFT + 'w', close_tab_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Quit"), FL_CTRL + FL_SHIFT + 'q', quit_cb},
	{nullptr},
	{N_("&Edit"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Copy"), FL_CTRL + FL_SHIFT + 'c', copy_cb},
	{N_("&Paste"), FL_CTRL + 'v', paste_cb},
	{N_("Select &all"), 0, select_all_cb},
	{N_("Clear the &scrollback"), 0, clear_cb, nullptr, FL_MENU_DIVIDER},
	{N_("P&references..."), 0, preferences_cb},
	{nullptr},
	{N_("&View"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Bigger letters"), FL_CTRL + '+', bigger_cb},
	{N_("&Smaller letters"), FL_CTRL + '-', smaller_cb},
	{N_("&Normal letters"), FL_CTRL + '0', normal_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Previous tab"), FL_CTRL + FL_Page_Up, previous_cb},
	{N_("Ne&xt tab"), FL_CTRL + FL_Page_Down, next_cb},
	{N_("Move tab &left"), FL_CTRL + FL_SHIFT + FL_Page_Up, left_cb},
	{N_("Move tab &right"), FL_CTRL + FL_SHIFT + FL_Page_Down, right_cb},
	{nullptr},
	{nullptr}};

class TerminalWindow : public edelib::Window {
public:
	using edelib::Window::Window;
	int handle(int event) override {
		if ((event == FL_KEYBOARD || event == FL_SHORTCUT) && Fl::event_key() == FL_Tab &&
		    Fl::event_state(FL_CTRL)) {
			if (Fl::event_state(FL_SHIFT)) previous_cb(nullptr, nullptr);
			else next_cb(nullptr, nullptr);
			return 1;
		}
		return edelib::Window::handle(event);
	}
};

void make_window() {
	constexpr int TOP = MENU_H + TabBar::HEIGHT;
	win = new TerminalWindow(640, 400, _("Terminal"));
	auto *bar = new Fl_Menu_Bar(0, 0, 640, MENU_H);
	ede_translate_menu(menu);
	bar->menu(menu);
	tabs_bar = new TabBar(0, MENU_H, 640);
	tabs_bar->on_choose = choose;
	tabs_bar->on_move = move_tab;
	tabs_bar->on_close = close_tab;
	tabs_bar->on_new = [] { new_tab({}); };
	area = new Fl_Group(0, TOP, 640, 400 - TOP);
	area->end();
	win->end();
	win->resizable(area);
	win->callback(quit_cb);

	// room for 80 columns and 24 rows with the chosen font
	int w = 640, h = 400;
	{
		Terminal probe(0, 0, 100, 100);
		probe.size_for(80, 24, w, h);
		Fl_Group::current(nullptr);
	}
	win->size(w, h + TOP);
	win->size_range(240, 140);
}

void usage(FILE *out) {
	std::fputs(_("Usage: ede-terminal [options] [-e command [arguments...]]\n\n"
	             "  -e command ...              run this instead of the shell (the last option)\n"
	             "  -w, --working-directory DIR start in this directory\n"
	             "  -T, --title TITLE           the title of the tab\n"
	             "  --hold                      keep the tab when the program ends\n"), out);
}

// False: the program ends now with `status`
bool parse(int argc, char **argv, Options &o, int &status) {
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		const char *value = i + 1 < argc ? argv[i + 1] : nullptr;
		if (a == "-e" && value) {
			o.command.assign(argv + i + 1, argv + argc);
			// "-e 'program arguments'" as one word, the way xterm takes it
			if (o.command.size() == 1 && o.command[0].find(' ') != std::string::npos &&
			    access(o.command[0].c_str(), X_OK) != 0)
				o.command = {"/bin/sh", "-c", o.command[0]};
			return true;
		}
		if ((a == "-w" || a == "--working-directory") && value) o.directory = argv[++i];
		else if ((a == "-T" || a == "--title") && value) o.title = argv[++i];
		else if (a == "--hold") o.hold = true;
		else {
			const bool help = a == "--help" || a == "-h";
			usage(help ? stdout : stderr);
			status = help ? 0 : 1;
			return false;
		}
	}
	return true;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-terminal");

	Options options;
	int status = 0;
	if (!parse(argc, argv, options, status)) return status;

	make_window();
	win->show();
	new_tab(options);
	if (tabs.empty()) return 1;
	Fl::add_timeout(0.5, title_timer);
	const int result = Fl::run();
	for (auto &t : tabs) {
		t->term->on_exit = nullptr;
		t->term->stop();
	}
	return result;
}
