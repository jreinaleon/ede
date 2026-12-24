// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A terminal as a FLTK widget: a program on a pseudo terminal, its text with a scrollback,
// selection, clipboard, font and colours. It takes its settings from EDE's database.
//
// Keys it keeps: everything a terminal program expects, Ctrl+C (copy if there is a selection,
// else interrupt), Ctrl+V (paste), Ctrl+Shift+C and V, Ctrl+Insert, Shift+Insert, Shift+PageUp
// and PageDown, Ctrl with +, - and 0 (size of the letters). Other Ctrl+Shift combinations,
// Ctrl+Tab and Ctrl+PageUp/Down are left to the window.

#pragma once

#include "Pty.h"
#include "Scheme.h"
#include "Screen.h"
#include "Settings.h"

#include <FL/Fl_Group.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Enumerations.H>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace edeterm {

class Terminal : public Fl_Group {
public:
	Terminal(int X, int Y, int W, int H);
	~Terminal() override;

	// Runs argv (empty: the user's shell) in cwd (empty: the current one), on a clear screen.
	// What ran before is ended. False if no terminal could be made.
	bool start(const std::vector<std::string> &argv = {}, const std::string &cwd = {});
	void stop();  // ends the program and what it started
	bool running() const { return running_; }

	// The program ended: its exit code, or 128 + signal. The text stays. To destroy the widget
	// from here use Fl::delete_widget().
	std::function<void(int status)> on_exit;
	std::function<void()> on_title;  // title() may have changed

	void send(const std::string &bytes);  // as if typed
	void print(const std::string &text);  // shown on the screen, not given to the program
	// The size of a widget that shows this many characters with the current font.
	void size_for(int cols, int rows, int &width, int &height) const;
	std::string text() const { return screen_.all_text(); }  // scrollback and screen

	// What the program calls itself, else the program in the foreground, else empty.
	std::string title() const;
	std::string foreground() const { return running_ ? pty_.foreground() : std::string(); }
	std::string cwd() const { return running_ ? pty_.cwd() : std::string(); }

	void apply_settings(const Settings &s);
	void zoom(int step);  // bigger or smaller letters; 0 goes back to the setting

	bool has_selection() const { return anchor_ != head_; }
	void copy();
	void paste();
	void select_all();
	void clear_scrollback();

	void resize(int X, int Y, int W, int H) override;
	int handle(int event) override;

protected:
	void draw() override;

private:
	static void read_cb(int, void *);
	static void write_cb(int, void *);
	static void poll_cb(void *);
	static void draw_cb(void *);
	static void size_cb(void *);
	static void scroll_cb(Fl_Widget *, void *);
	static void drag_cb(void *);

	void measure();
	void apply_size();
	bool read_some();
	void flush();
	void finish(int status);
	void changed();  // redraw soon
	void update_scrollbar();
	long long view_top() const;
	void scroll_by(long long lines);
	void scroll_to_end() { view_ = -1; changed(); }
	void clear_selection();
	int key_event();
	int mouse_event(int event);
	Pos pos_at(int x, int y, bool half) const;
	void select_word(Pos p);
	void context_menu();
	uint32_t rgb(const Color &c, uint32_t fallback) const;

	Screen screen_;
	Pty pty_;
	Settings settings_;
	Scheme scheme_;
	Fl_Scrollbar *bar_;
	std::string pending_;  // input the program has not taken yet
	std::string seen_title_;
	bool running_ = false, draw_waiting_ = false, selecting_ = false, writing_ = false;
	long long view_ = -1;  // first line shown while scrolled back; -1: follow the output
	Pos anchor_, head_, pivot_end_;
	int click_unit_ = 0;  // 0 characters, 1 words, 2 lines
	int font_size_ = 13;
	Fl_Font face_ = FL_COURIER;
	double cell_w_ = 8;
	int cell_h_ = 16, ascent_ = 12;
};

// The families of fixed width the system has.
std::vector<std::string> monospace_families();

}  // namespace edeterm
