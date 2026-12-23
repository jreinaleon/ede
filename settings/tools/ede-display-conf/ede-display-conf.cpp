// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-display-conf: resolution, position and scale of the screens.
 *
 * The screens are read and changed with wlr-output-management; what the person keeps is saved in
 * the EDE database (output.NAME.mode, .position, .scale), from where the compositor gets it at login.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/fl_draw.H>

#include <wayland-client.h>
#include "wlr-output-management-unstable-v1-client-protocol.h"

#include <edelib/CompositorSession.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(window_center_on_screen)

/* Safeguards */
static const int REPLY_TIMEOUT_MS = 5000; /* the compositor answering a request */
static const int REVERT_SECONDS = 15;     /* to keep a change before it is undone */
static const int POSITION_MAX = 32767;

/* ---- what the compositor tells ---- */

struct Mode {
	zwlr_output_mode_v1 *proxy = nullptr;
	int width = 0, height = 0, refresh = 0; /* refresh in mHz */
	bool preferred = false;
};

struct Head {
	zwlr_output_head_v1 *proxy = nullptr;
	std::string name, description;
	std::vector<std::unique_ptr<Mode>> modes;
	Mode *current = nullptr;
	bool enabled = false;
	int x = 0, y = 0, transform = WL_OUTPUT_TRANSFORM_NORMAL;
	double scale = 1.0;
};

static wl_display *display;
static zwlr_output_manager_v1 *manager;
static std::vector<std::unique_ptr<Head>> heads;
static uint32_t serial;
static bool changed; /* a `done` arrived that the window has not seen */

static void mode_size(void *data, zwlr_output_mode_v1 *, int32_t width, int32_t height) {
	Mode *m = static_cast<Mode *>(data);
	m->width = width;
	m->height = height;
}
static void mode_refresh(void *data, zwlr_output_mode_v1 *, int32_t refresh) {
	static_cast<Mode *>(data)->refresh = refresh;
}
static void mode_preferred(void *data, zwlr_output_mode_v1 *) {
	static_cast<Mode *>(data)->preferred = true;
}
static void mode_finished(void *data, zwlr_output_mode_v1 *proxy) {
	for(auto &h : heads) {
		auto it = std::find_if(h->modes.begin(), h->modes.end(),
		                       [data](const std::unique_ptr<Mode> &m) { return m.get() == data; });
		if(it == h->modes.end()) continue;
		if(h->current == it->get()) h->current = nullptr;
		h->modes.erase(it);
		break;
	}
	if(zwlr_output_mode_v1_get_version(proxy) >= ZWLR_OUTPUT_MODE_V1_RELEASE_SINCE_VERSION)
		zwlr_output_mode_v1_release(proxy);
	else
		zwlr_output_mode_v1_destroy(proxy);
}
static const zwlr_output_mode_v1_listener mode_listener = {
	mode_size, mode_refresh, mode_preferred, mode_finished
};

static Head *head_of(void *data) { return static_cast<Head *>(data); }

static void head_name(void *data, zwlr_output_head_v1 *, const char *name) { head_of(data)->name = name; }
static void head_description(void *data, zwlr_output_head_v1 *, const char *text) {
	head_of(data)->description = text;
}
static void head_physical_size(void *, zwlr_output_head_v1 *, int32_t, int32_t) {}
static void head_mode(void *data, zwlr_output_head_v1 *, zwlr_output_mode_v1 *proxy) {
	std::unique_ptr<Mode> m(new Mode);
	m->proxy = proxy;
	zwlr_output_mode_v1_add_listener(proxy, &mode_listener, m.get());
	head_of(data)->modes.push_back(std::move(m));
}
static void head_enabled(void *data, zwlr_output_head_v1 *, int32_t enabled) {
	head_of(data)->enabled = enabled != 0;
}
static void head_current_mode(void *data, zwlr_output_head_v1 *, zwlr_output_mode_v1 *proxy) {
	Head *h = head_of(data);
	for(auto &m : h->modes)
		if(m->proxy == proxy) h->current = m.get();
}
static void head_position(void *data, zwlr_output_head_v1 *, int32_t x, int32_t y) {
	head_of(data)->x = x;
	head_of(data)->y = y;
}
static void head_transform(void *data, zwlr_output_head_v1 *, int32_t transform) {
	head_of(data)->transform = transform;
}
static void head_scale(void *data, zwlr_output_head_v1 *, wl_fixed_t scale) {
	head_of(data)->scale = wl_fixed_to_double(scale);
}
static void head_finished(void *data, zwlr_output_head_v1 *proxy) {
	for(auto it = heads.begin(); it != heads.end(); ++it) {
		if(it->get() != data) continue;
		heads.erase(it);
		break;
	}
	if(zwlr_output_head_v1_get_version(proxy) >= ZWLR_OUTPUT_HEAD_V1_RELEASE_SINCE_VERSION)
		zwlr_output_head_v1_release(proxy);
	else
		zwlr_output_head_v1_destroy(proxy);
}
static void head_text(void *, zwlr_output_head_v1 *, const char *) {}
static void head_adaptive_sync(void *, zwlr_output_head_v1 *, uint32_t) {}
static const zwlr_output_head_v1_listener head_listener = {
	head_name, head_description, head_physical_size, head_mode, head_enabled, head_current_mode,
	head_position, head_transform, head_scale, head_finished, head_text, head_text, head_text,
	head_adaptive_sync
};

static void manager_head(void *, zwlr_output_manager_v1 *, zwlr_output_head_v1 *proxy) {
	std::unique_ptr<Head> h(new Head);
	h->proxy = proxy;
	zwlr_output_head_v1_add_listener(proxy, &head_listener, h.get());
	heads.push_back(std::move(h));
}
static void manager_done(void *, zwlr_output_manager_v1 *, uint32_t s) {
	serial = s;
	changed = true;
}
static void manager_finished(void *, zwlr_output_manager_v1 *m) {
	zwlr_output_manager_v1_destroy(m);
	manager = nullptr;
	changed = true;
}
static const zwlr_output_manager_v1_listener manager_listener = {
	manager_head, manager_done, manager_finished
};

static void registry_global(void *, wl_registry *registry, uint32_t name, const char *interface,
                            uint32_t version) {
	if(strcmp(interface, zwlr_output_manager_v1_interface.name) != 0 || manager) return;
	manager = static_cast<zwlr_output_manager_v1 *>(wl_registry_bind(
	    registry, name, &zwlr_output_manager_v1_interface, std::min(version, 4u)));
	zwlr_output_manager_v1_add_listener(manager, &manager_listener, nullptr);
}
static void registry_remove(void *, wl_registry *, uint32_t) {}
static const wl_registry_listener registry_listener = {registry_global, registry_remove};

/* A connection of its own, apart from the one of FLTK. */
static bool connect_outputs(void) {
	display = wl_display_connect(nullptr);
	if(!display) return false;
	wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	if(wl_display_roundtrip(display) < 0 || !manager) return false;
	return wl_display_roundtrip(display) >= 0; /* the screens */
}

/* Reads what has arrived; waits at most timeout ms for it. False if the connection is lost. */
static bool dispatch(int timeout) {
	while(wl_display_prepare_read(display) != 0)
		if(wl_display_dispatch_pending(display) < 0) return false;
	wl_display_flush(display);
	pollfd fd = {wl_display_get_fd(display), POLLIN, 0};
	if(poll(&fd, 1, timeout) > 0) {
		if(wl_display_read_events(display) < 0) return false;
	} else {
		wl_display_cancel_read(display);
	}
	return wl_display_dispatch_pending(display) >= 0;
}

/* ---- what the person chooses ---- */

struct Screen {
	std::string name, description;
	bool enabled = false;
	int width = 0, height = 0, refresh = 0;
	int x = 0, y = 0, transform = WL_OUTPUT_TRANSFORM_NORMAL;
	double scale = 1.0;

	bool sideways() const { return (transform & 1) != 0; }
	/* size in layout coordinates, as the compositor computes it */
	int layout_width() const { return std::max(1, (int)((sideways() ? height : width) / scale)); }
	int layout_height() const { return std::max(1, (int)((sideways() ? width : height) / scale)); }

	bool same(const Screen &o) const {
		return name == o.name && width == o.width && height == o.height && refresh == o.refresh &&
		       x == o.x && y == o.y && fabs(scale - o.scale) < 0.005;
	}
};

static std::vector<Screen> read_screens(void) {
	std::vector<Screen> list;
	for(auto &h : heads) {
		Screen s;
		s.name = h->name;
		s.description = h->description;
		s.enabled = h->enabled;
		s.x = h->x;
		s.y = h->y;
		s.transform = h->transform;
		s.scale = h->scale;
		if(h->current) {
			s.width = h->current->width;
			s.height = h->current->height;
			s.refresh = h->current->refresh;
		}
		list.push_back(s);
	}
	std::sort(list.begin(), list.end(), [](const Screen &a, const Screen &b) { return a.name < b.name; });
	return list;
}

static Head *find_head(const std::string &name) {
	for(auto &h : heads)
		if(h->name == name) return h.get();
	return nullptr;
}

static int answer; /* 0 waiting, 1 applied, -1 refused */

static void config_succeeded(void *, zwlr_output_configuration_v1 *) { answer = 1; }
static void config_failed(void *, zwlr_output_configuration_v1 *) { answer = -1; }
static const zwlr_output_configuration_v1_listener config_listener = {
	config_succeeded, config_failed, config_failed /* cancelled: the screens changed meanwhile */
};

static long long now_ms(void) {
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Asks the compositor for these screens; false if it did not apply them. */
static bool send_screens(const std::vector<Screen> &list) {
	if(!manager) return false;
	zwlr_output_configuration_v1 *config = zwlr_output_manager_v1_create_configuration(manager, serial);
	zwlr_output_configuration_v1_add_listener(config, &config_listener, nullptr);

	/* every screen has to be named, changed or not */
	std::vector<zwlr_output_configuration_head_v1 *> made;
	for(auto &h : heads) {
		if(!h->enabled) {
			zwlr_output_configuration_v1_disable_head(config, h->proxy);
			continue;
		}
		zwlr_output_configuration_head_v1 *c = zwlr_output_configuration_v1_enable_head(config, h->proxy);
		made.push_back(c);
		for(const Screen &s : list) {
			if(s.name != h->name) continue;
			Mode *mode = nullptr;
			for(auto &m : h->modes)
				if(m->width == s.width && m->height == s.height && m->refresh == s.refresh) mode = m.get();
			if(mode)
				zwlr_output_configuration_head_v1_set_mode(c, mode->proxy);
			zwlr_output_configuration_head_v1_set_position(c, s.x, s.y);
			zwlr_output_configuration_head_v1_set_scale(c, wl_fixed_from_double(s.scale));
		}
	}

	answer = 0;
	zwlr_output_configuration_v1_apply(config);
	long long end = now_ms() + REPLY_TIMEOUT_MS;
	while(answer == 0 && now_ms() < end)
		if(!dispatch(100)) break;

	for(auto *c : made) zwlr_output_configuration_head_v1_destroy(c);
	zwlr_output_configuration_v1_destroy(config);
	wl_display_roundtrip(display); /* the new state */
	return answer == 1;
}

/* Saves what was kept, for the next login. */
static bool save_screens(const std::vector<Screen> &list) {
	bool ok = true;
	for(const Screen &s : list) {
		if(!s.enabled || s.name.empty()) continue;
		std::string key = "output." + s.name;
		char text[64];
		if(s.width > 0 && s.height > 0) {
			if(s.refresh > 0)
				snprintf(text, sizeof(text), "%dx%d@%d", s.width, s.height, s.refresh);
			else
				snprintf(text, sizeof(text), "%dx%d", s.width, s.height);
			ok = compositor_setting_set(key + ".mode", text) && ok;
		}
		/* written by hand: the decimal point must not follow the language */
		long thousandths = lround(s.scale * 1000);
		snprintf(text, sizeof(text), "%ld.%03ld", thousandths / 1000, thousandths % 1000);
		ok = compositor_setting_set(key + ".scale", text) && ok;
		snprintf(text, sizeof(text), "%d,%d", s.x, s.y);
		ok = compositor_setting_set(key + ".position", text) && ok;
	}
	return ok;
}

/* ---- arranging ---- */

static std::vector<Screen> edit;
static int selected;

static bool overlaps(const Screen &a, int x, int y, const Screen &b) {
	return x < b.x + b.layout_width() && x + a.layout_width() > b.x &&
	       y < b.y + b.layout_height() && y + a.layout_height() > b.y;
}

/* the layout starts at 0,0 */
static void normalize(void) {
	int x = 0, y = 0;
	bool first = true;
	for(const Screen &s : edit) {
		if(!s.enabled) continue;
		x = first ? s.x : std::min(x, s.x);
		y = first ? s.y : std::min(y, s.y);
		first = false;
	}
	for(Screen &s : edit) {
		if(!s.enabled) continue;
		s.x = std::min(s.x - x, POSITION_MAX);
		s.y = std::min(s.y - y, POSITION_MAX);
	}
}

/* Puts a dragged screen against the edge of another one, the nearest to where it was dropped. */
static void snap(int index) {
	Screen &s = edit[index];
	int best_x = s.x, best_y = s.y;
	long best = -1;
	for(int i = 0; i < (int)edit.size(); i++) {
		const Screen &o = edit[i];
		if(i == index || !o.enabled) continue;
		int w = s.layout_width(), h = s.layout_height(), ow = o.layout_width(), oh = o.layout_height();
		/* along the shared edge: what was dropped, kept touching; close edges line up */
		int along_x = std::max(o.x - w + 1, std::min(s.x, o.x + ow - 1));
		int along_y = std::max(o.y - h + 1, std::min(s.y, o.y + oh - 1));
		if(abs(along_x - o.x) < ow / 10) along_x = o.x;
		if(abs(along_y - o.y) < oh / 10) along_y = o.y;
		const int at[4][2] = {{o.x - w, along_y}, {o.x + ow, along_y}, {along_x, o.y - h}, {along_x, o.y + oh}};
		for(const int *p : at) {
			bool free_place = true;
			for(int k = 0; k < (int)edit.size(); k++)
				if(k != index && edit[k].enabled && overlaps(s, p[0], p[1], edit[k])) free_place = false;
			if(!free_place) continue;
			long dx = p[0] - s.x, dy = p[1] - s.y, d = dx * dx + dy * dy;
			if(best < 0 || d < best) {
				best = d;
				best_x = p[0];
				best_y = p[1];
			}
		}
	}
	s.x = best_x;
	s.y = best_y;
	normalize();
}

/* A screen changed size: those to its right and below move with its edge. */
static void resized(int index, int old_width, int old_height) {
	const Screen &s = edit[index];
	for(int i = 0; i < (int)edit.size(); i++) {
		Screen &o = edit[i];
		if(i == index || !o.enabled) continue;
		if(o.x >= s.x + old_width) o.x += s.layout_width() - old_width;
		if(o.y >= s.y + old_height) o.y += s.layout_height() - old_height;
	}
	normalize();
}

/* ---- the window ---- */

static AppWindow *win;
static Fl_Choice *screen_choice, *size_choice, *rate_choice, *scale_choice;
static Fl_Spinner *x_input, *y_input;
static Fl_Button *ok_button, *apply_button;
static std::vector<std::pair<int, int>> sizes;
static std::vector<int> rates;
static std::vector<double> scales;
static bool busy; /* a change is being applied or confirmed */

static void show_screen(void);

/* a menu label takes "/", "&", "_" and "\" as commands */
static std::string plain(const std::string &text) {
	std::string out;
	for(char c : text) {
		if(c == '/' || c == '\\' || c == '&' || c == '_') out += '\\';
		out += c;
	}
	return out;
}

/* The screens drawn to scale; the selected one can be dragged. */
class Arrangement : public Fl_Widget {
	double factor = 1;
	int origin_x = 0, origin_y = 0;
	int drag_x = 0, drag_y = 0, start_x = 0, start_y = 0;
	bool dragging = false;

	void fit() {
		int right = 1, bottom = 1;
		for(const Screen &s : edit) {
			if(!s.enabled) continue;
			right = std::max(right, s.x + s.layout_width());
			bottom = std::max(bottom, s.y + s.layout_height());
		}
		factor = std::min((w() - 40) / (double)right, (h() - 30) / (double)bottom) * 0.9;
		origin_x = x() + (w() - (int)(right * factor)) / 2;
		origin_y = y() + (h() - (int)(bottom * factor)) / 2;
	}

public:
	Arrangement(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	void draw() override {
		if(!dragging) fit();
		fl_draw_box(FL_DOWN_BOX, x(), y(), w(), h(), FL_DARK2);
		fl_push_clip(x() + 2, y() + 2, w() - 4, h() - 4);
		fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
		for(int i = 0; i < (int)edit.size(); i++) {
			const Screen &s = edit[i];
			if(!s.enabled) continue;
			int X = origin_x + (int)(s.x * factor), Y = origin_y + (int)(s.y * factor);
			int W = (int)(s.layout_width() * factor), H = (int)(s.layout_height() * factor);
			Fl_Color fill = i == selected ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
			fl_rectf(X, Y, W, H, fill);
			fl_color(FL_FOREGROUND_COLOR);
			fl_rect(X, Y, W, H);
			fl_color(fl_contrast(FL_FOREGROUND_COLOR, fill));
			fl_draw(s.name.c_str(), X, Y, W, H, FL_ALIGN_CENTER, nullptr, 0);
		}
		fl_pop_clip();
	}

	int handle(int event) override {
		switch(event) {
		case FL_PUSH:
			for(int i = (int)edit.size() - 1; i >= 0; i--) {
				const Screen &s = edit[i];
				if(!s.enabled) continue;
				if(!Fl::event_inside(origin_x + (int)(s.x * factor), origin_y + (int)(s.y * factor),
				                     (int)(s.layout_width() * factor), (int)(s.layout_height() * factor)))
					continue;
				selected = i;
				dragging = true;
				drag_x = Fl::event_x();
				drag_y = Fl::event_y();
				start_x = s.x;
				start_y = s.y;
				screen_choice->value(i);
				show_screen();
				return 1;
			}
			return 0;
		case FL_DRAG:
			if(!dragging) return 0;
			edit[selected].x = start_x + (int)((Fl::event_x() - drag_x) / factor);
			edit[selected].y = start_y + (int)((Fl::event_y() - drag_y) / factor);
			redraw();
			return 1;
		case FL_RELEASE:
			if(!dragging) return 0;
			dragging = false;
			if(edit[selected].x != start_x || edit[selected].y != start_y) snap(selected);
			show_screen();
			return 1;
		}
		return Fl_Widget::handle(event);
	}
};

static Arrangement *arrangement;

/* the controls follow the selected screen */
static void show_screen(void) {
	size_choice->clear();
	rate_choice->clear();
	scale_choice->clear();
	sizes.clear();
	rates.clear();
	scales = {1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0};

	bool usable = selected >= 0 && selected < (int)edit.size() && edit[selected].enabled;
	for(Fl_Widget *w : {(Fl_Widget *)size_choice, (Fl_Widget *)rate_choice, (Fl_Widget *)scale_choice,
	                    (Fl_Widget *)x_input, (Fl_Widget *)y_input}) {
		if(usable) w->activate();
		else w->deactivate();
	}
	if(!usable) {
		arrangement->redraw();
		return;
	}
	const Screen &s = edit[selected];

	Head *h = find_head(s.name);
	if(h)
		for(auto &m : h->modes) sizes.push_back({m->width, m->height});
	sizes.push_back({s.width, s.height});
	std::sort(sizes.rbegin(), sizes.rend());
	sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
	char text[64];
	for(const auto &size : sizes) {
		snprintf(text, sizeof(text), "%d x %d", size.first, size.second);
		size_choice->add(text);
		if(size.first == s.width && size.second == s.height) size_choice->value(size_choice->size() - 2);
	}

	if(h)
		for(auto &m : h->modes)
			if(m->width == s.width && m->height == s.height) rates.push_back(m->refresh);
	rates.push_back(s.refresh);
	std::sort(rates.rbegin(), rates.rend());
	rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
	for(int r : rates) {
		if(r > 0)
			snprintf(text, sizeof(text), "%.3f Hz", r / 1000.0);
		else
			snprintf(text, sizeof(text), "%s", _("Default"));
		rate_choice->add(text);
		if(r == s.refresh) rate_choice->value(rate_choice->size() - 2);
	}

	if(std::none_of(scales.begin(), scales.end(), [&s](double v) { return fabs(v - s.scale) < 0.005; })) {
		scales.push_back(s.scale);
		std::sort(scales.begin(), scales.end());
	}
	for(double v : scales) {
		snprintf(text, sizeof(text), "%ld%%", lround(v * 100));
		scale_choice->add(text);
		if(fabs(v - s.scale) < 0.005) scale_choice->value(scale_choice->size() - 2);
	}

	x_input->value(s.x);
	y_input->value(s.y);
	arrangement->redraw();
}

/* starts again from what the screens are now */
static void reload(void) {
	changed = false;
	std::string name = selected >= 0 && selected < (int)edit.size() ? edit[selected].name : "";
	edit = read_screens();
	selected = 0;
	screen_choice->clear();
	for(int i = 0; i < (int)edit.size(); i++) {
		const Screen &s = edit[i];
		/* the name keeps two equal screens apart */
		std::string label = s.description.empty() ? s.name : s.name + " (" + s.description + ")";
		if(!s.enabled) label += std::string(" - ") + _("off");
		screen_choice->add(plain(label).c_str());
		if(s.name == name) selected = i;
	}
	screen_choice->value(selected);
	if(manager) {
		ok_button->activate();
		apply_button->activate();
	} else {
		ok_button->deactivate();
		apply_button->deactivate();
	}
	show_screen();
}

static void screen_cb(Fl_Widget *, void *) {
	selected = screen_choice->value();
	show_screen();
}

static void size_cb(Fl_Widget *, void *) {
	int i = size_choice->value();
	if(i < 0 || i >= (int)sizes.size()) return;
	Screen &s = edit[selected];
	int old_width = s.layout_width(), old_height = s.layout_height();
	s.width = sizes[i].first;
	s.height = sizes[i].second;
	/* the preferred refresh rate of that size, else the highest */
	int refresh = 0;
	bool preferred = false;
	if(Head *h = find_head(s.name))
		for(auto &m : h->modes) {
			if(m->width != s.width || m->height != s.height || preferred) continue;
			if(m->preferred || m->refresh > refresh) refresh = m->refresh;
			preferred = m->preferred;
		}
	s.refresh = refresh;
	resized(selected, old_width, old_height);
	show_screen();
}

static void rate_cb(Fl_Widget *, void *) {
	int i = rate_choice->value();
	if(i >= 0 && i < (int)rates.size()) edit[selected].refresh = rates[i];
}

static void scale_cb(Fl_Widget *, void *) {
	int i = scale_choice->value();
	if(i < 0 || i >= (int)scales.size()) return;
	Screen &s = edit[selected];
	int old_width = s.layout_width(), old_height = s.layout_height();
	s.scale = scales[i];
	resized(selected, old_width, old_height);
	show_screen();
}

static void position_cb(Fl_Widget *, void *) {
	edit[selected].x = (int)x_input->value();
	edit[selected].y = (int)y_input->value();
	arrangement->redraw();
}

/* ---- keeping or undoing a change ---- */

struct Confirm {
	std::unique_ptr<Fl_Window> window;
	Fl_Box *text;
	int left;
	bool keep;
};

static void countdown_text(Confirm *c) {
	char text[200];
	snprintf(text, sizeof(text), _("Keep this screen configuration?\n\nThe previous one comes back in %d seconds."),
	         c->left);
	c->text->copy_label(text);
}

static void tick_cb(void *data) {
	Confirm *c = static_cast<Confirm *>(data);
	if(--c->left <= 0) {
		c->window->hide();
		return;
	}
	countdown_text(c);
	Fl::repeat_timeout(1.0, tick_cb, data);
}

static void keep_cb(Fl_Widget *, void *data) {
	Confirm *c = static_cast<Confirm *>(data);
	c->keep = true;
	c->window->hide();
}

static void revert_cb(Fl_Widget *, void *data) {
	static_cast<Confirm *>(data)->window->hide();
}

/* True if the person keeps the change. Undoing is what happens if nobody can see the screen. */
static bool confirm(void) {
	Confirm c = {nullptr, nullptr, REVERT_SECONDS, false};
	c.window = std::make_unique<Fl_Window>(380, 140, _("Screens"));
	c.window->begin();
		c.text = new Fl_Box(15, 10, 350, 80);
		c.text->align(FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
		Fl_Button *keep = new Fl_Button(105, 100, 120, 28, _("&Keep"));
		keep->callback(keep_cb, &c);
		Fl_Return_Button *revert = new Fl_Return_Button(245, 100, 120, 28, _("&Revert"));
		revert->callback(revert_cb, &c);
	c.window->end();
	c.window->callback(revert_cb, &c); /* Escape and the close button */
	c.window->set_modal();
	countdown_text(&c);
	window_center_on_screen(c.window.get());
	c.window->show();
	revert->take_focus();
	Fl::add_timeout(1.0, tick_cb, &c);
	while(c.window->shown()) Fl::wait();
	Fl::remove_timeout(tick_cb, &c);
	return c.keep;
}

/* False if the change was refused or undone. */
static bool apply(void) {
	if(busy || !manager) return false;
	busy = true;
	normalize();
	std::vector<Screen> before = read_screens(), wanted = edit;

	bool differs = before.size() != wanted.size();
	for(size_t i = 0; !differs && i < wanted.size(); i++) differs = !wanted[i].same(before[i]);

	bool done = true;
	if(differs) {
		if(!send_screens(wanted)) {
			alert(_("The screen configuration could not be applied"));
			done = false;
		} else if(!confirm()) {
			if(!send_screens(before))
				alert(_("The previous screen configuration could not be restored"));
			done = false;
		}
	}
	if(done && !save_screens(read_screens()))
		alert(_("The screen configuration could not be saved"));
	busy = false;
	reload();
	return done;
}

static void apply_cb(Fl_Widget *, void *) { apply(); }

static void ok_cb(Fl_Widget *, void *) {
	if(apply()) win->hide();
}

static void cancel_cb(Fl_Widget *, void *) {
	if(!busy) win->hide();
}

/* screens plugged or unplugged, or changed by somebody else */
static void wayland_cb(FL_SOCKET fd, void *) {
	if(!dispatch(0)) {
		Fl::remove_fd(fd);
		manager = nullptr;
		changed = true;
	}
	if(changed && !busy) reload();
}

static Fl_Choice *choice(int y, const char *label, Fl_Callback *cb) {
	Fl_Choice *c = new Fl_Choice(150, y, 340, 25, label);
	c->callback(cb);
	return c;
}

static Fl_Spinner *position(int X, const char *label) {
	Fl_Spinner *s = new Fl_Spinner(X, 355, 90, 25, label);
	s->range(0, POSITION_MAX);
	s->step(10);
	s->callback(position_cb);
	return s;
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-display-conf");

	if(!edelib::single_instance("ede-display-conf", argc, argv))
		return 0;

	if(!compositor_session()) {
		alert(_("The screen settings need the EDE compositor"));
		return 1;
	}
	if(!connect_outputs()) {
		alert(_("The compositor does not let the screens be configured"));
		return 1;
	}

	win = new AppWindow(500, 430, _("Screens"));
	win->begin();
		arrangement = new Arrangement(10, 10, 480, 190);
		arrangement->tooltip(_("Drag a screen to where it stands"));
		screen_choice = choice(210, _("Screen:"), screen_cb);
		size_choice = choice(245, _("Resolution:"), size_cb);
		rate_choice = choice(280, _("Refresh rate:"), rate_cb);
		scale_choice = choice(315, _("Scale:"), scale_cb);
		x_input = position(150, _("Position, across:"));
		y_input = position(340, _("down:"));

		ok_button = new Fl_Button(215, 395, 85, 25, _("&OK"));
		ok_button->callback(ok_cb);
		Fl_Button *cancel = new Fl_Button(310, 395, 85, 25, _("&Cancel"));
		cancel->callback(cancel_cb);
		apply_button = new Fl_Button(405, 395, 85, 25, _("&Apply"));
		apply_button->callback(apply_cb);
	win->end();
	win->callback(cancel_cb);

	reload();
	Fl::add_fd(wl_display_get_fd(display), FL_READ, wayland_cb);

	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
