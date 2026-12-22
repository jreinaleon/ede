// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the window needs from a web engine. The window knows nothing of WPE WebKit: a page is
// an FLTK widget, and what a page asks of the user comes back through Host. Every answer is a
// function that can be called later, so no engine callback ever waits for a dialog.
#pragma once

#include <FL/Fl_Widget.H>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace web {

class Page;

// An entry of the context menu of a page or of a <select> list
struct Choice {
	std::string label;
	bool separator = false;
	bool enabled = true;
	bool chosen = false;
	int id = 0;  // what is given back when picked
};

enum class Permission { Location, Camera, Microphone, Notifications, Other };

class Host {
public:
	virtual ~Host() = default;
	// true if the key being handled is a shortcut of the window: the page does not get it
	virtual bool reserved_key() = 0;
	// title, address, loading state or history of the page changed
	virtual void changed(Page &page) = 0;
	// a load ended well: the moment to write the history
	virtual void visited(Page &page) = 0;
	// the page under the pointer is a link (empty: it is not)
	virtual void hover(Page &page, const std::string &uri) = 0;
	// open a tab for a link or a window.open(); nullptr if it cannot be done
	virtual Page *open_tab(Page &opener, bool foreground) = 0;
	// the page asks to be closed (window.close())
	virtual void close_tab(Page &page) = 0;
	virtual void alert(Page &page, std::string text, std::function<void()> done) = 0;
	virtual void confirm(Page &page, std::string text, std::function<void(bool)> done) = 0;
	virtual void prompt(Page &page, std::string text, std::string value,
	                    std::function<void(std::optional<std::string>)> done) = 0;
	virtual void permission(Page &page, Permission what, std::function<void(bool)> done) = 0;
	// HTTP authentication
	virtual void credentials(Page &page, std::string where,
	                         std::function<void(std::optional<std::pair<std::string, std::string>>)> done) = 0;
	virtual void choose_files(Page &page, bool many, std::function<void(std::vector<std::string>)> done) = 0;
	// menu at (x, y) of the window; done gets the id, or nothing
	virtual void menu(Page &page, std::vector<Choice> entries, int x, int y,
	                  std::function<void(std::optional<int>)> done) = 0;
	// the full path for a download (empty: do not download)
	virtual std::string download_to(const std::string &suggested) = 0;
	// state of the downloads, for the status line
	virtual void download_state(const std::string &path, double fraction, bool finished,
	                            const std::string &error) = 0;
	// a page wants the whole screen (a video) or leaves it
	virtual void fullscreen(Page &page, bool on) = 0;
};

// One tab: the widget shows the web page and takes the pointer and the keyboard
class Page : public Fl_Widget {
public:
	Page(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
	virtual void load(const std::string &uri) = 0;
	virtual void load_html(const std::string &html, const std::string &base_uri) = 0;
	virtual void back() = 0;
	virtual void forward() = 0;
	virtual void reload() = 0;
	virtual void stop() = 0;
	virtual bool can_back() const = 0;
	virtual bool can_forward() const = 0;
	virtual bool loading() const = 0;
	virtual double progress() const = 0;
	virtual std::string title() const = 0;
	virtual std::string uri() const = 0;
	// true if the connection is HTTPS with a good certificate
	virtual bool secure() const = 0;
	virtual void zoom(double factor) = 0;
	// search in the page; forward false: backwards; an empty text ends the search
	virtual void find(const std::string &text, bool forward) = 0;
	// "Copy", "Paste", "SelectAll"...
	virtual void edit(const char *command) = 0;
};

struct EngineSettings {
	std::string data_dir;   // cookies and site data, kept
	std::string cache_dir;  // can be deleted
};

class Engine {
public:
	virtual ~Engine() = default;
	// related: the page that asked for this one (window.open), or nullptr
	virtual Page *page(int x, int y, int w, int h, Host &host, Page *related) = 0;
	virtual void clear_site_data() = 0;
	// version of the engine, for About
	virtual std::string name() const = 0;
};

// nullptr, with the reason in error, if the engine cannot start
std::unique_ptr<Engine> start_engine(const EngineSettings &settings, std::string &error);

}  // namespace web
