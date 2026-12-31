// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Volume applet for ede-panel (PipeWire through wpctl, or PulseAudio through pactl)
 * Copyright (C) 2026 EDE Authors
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

/*
 * The applet shows the volume of the default output as an icon, with the level in the tooltip.
 * Left click opens a popup with a volume slider, a mute button and a button for the mixer;
 * mouse wheel changes the volume, middle click toggles mute and right click opens the mixer
 * (ede-mixer, else pavucontrol) if one is installed. The sound server is driven through its command line tool,
 * so it works the same with PipeWire (wpctl) and PulseAudio (pactl, also provided by
 * pipewire-pulse); with neither installed the applet hides itself.
 */

#include <edelib/Rounded.h>
#include "Applet.h"
#include "AppletHover.h"

#include <memory>
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_draw.H>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <edelib/IconLoader.h>
#include <edelib/Handle.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(run_async)

#define UPDATE_INTERVAL 2.0
#define VOLUME_STEP     5
#define POPUP_W         90
#define POPUP_H         190

enum VolumeBackend {
	BACKEND_NONE,
	BACKEND_WPCTL,
	BACKEND_PACTL
};

static bool have_program(const char *name) {
	char cmd[128];
	snprintf(cmd, sizeof(cmd), "command -v %s >/dev/null 2>&1", name);
	return system(cmd) == 0;
}

/* run a fixed command and return the first line of its output */
static bool read_command(const char *cmd, char *buf, size_t sz) {
	edelib::PipeHandle f(popen(cmd, "re"));
	if(!f) return false;

	return fgets(buf, (int)sz, f.get()) != NULL;
}

/* EDE's mixer, else pavucontrol */
static const char *find_mixer(void) {
	if(have_program("ede-mixer")) return "ede-mixer";
	if(have_program("pavucontrol")) return "pavucontrol";
	return NULL;
}

static void volume_refresh(void *o);
static void popup_reopen_allowed(void *o);
class Volume;
static void applet_popup_closed(Volume *v);

/* slider that changes the volume in steps on the mouse wheel, like the applet icon */
class VolumeSlider : public Fl_Slider {
public:
	VolumeSlider(int X, int Y, int W, int H) : Fl_Slider(X, Y, W, H) { }
	int handle(int e) {
		if(e == FL_MOUSEWHEEL) {
			if(Fl::event_dy() == 0) return 1;
			/* the slider runs from 100 (top) to 0 (bottom); wheel up raises the volume */
			value(clamp(value() - Fl::event_dy() * VOLUME_STEP));
			do_callback();
			return 1;
		}
		return Fl_Slider::handle(e);
	}
};

/*
 * Background of the popup. It takes the pointer where no other widget is: FLTK treats a
 * tooltip-kind window under the pointer as its own tooltip and would resize the popup.
 */
class PopupBackground : public Fl_Box {
public:
	PopupBackground(int X, int Y, int W, int H) : Fl_Box(FL_UP_BOX, X, Y, W, H, 0) { }
	int handle(int e) {
		if(e == FL_ENTER || e == FL_MOVE) return 1;
		return Fl_Box::handle(e);
	}
};

/* popup shown above the applet; the compositor closes it on a click outside */
class VolumePopup : public Fl_Double_Window, public edelib::RoundedPopup {
public:
	Volume            *applet;
	VolumeSlider      *slider;
	Fl_Box            *percent;
	Fl_Light_Button   *mute;
	Fl_Button         *mixer;
	bool               reopen_blocked;

	VolumePopup(Volume *a);
	void hide(void) {
		/* the click outside that closed the popup may be the one on the applet: do not reopen at once */
		reopen_blocked = true;
		Fl::remove_timeout(popup_reopen_allowed, this);
		Fl::add_timeout(0.4, popup_reopen_allowed, this);
		Fl_Double_Window::hide();
		applet_popup_closed(applet);
	}
	int handle(int e);
};

static void popup_reopen_allowed(void *o) {
	((VolumePopup*)o)->reopen_blocked = false;
}

class Volume : public Fl_Box {
private:
	VolumeBackend backend;
	int  level;  /* percent, -1 when unknown */
	bool muted;
	const char *icon_name;
	/*
	 * Two buffers used in turn: FLTK tells tooltips apart by the address of their text,
	 * so a new level must come in another buffer for a shown tooltip to be updated.
	 */
	char tips[2][64];
	int  tip_idx;
	char *tip;
	std::unique_ptr<VolumePopup> popup;


	void query(void);
	void update_view(void);
	bool run_command(const char *wpctl_args, const char *pactl_args);
	void show_popup(void);
public:
	Volume();
	~Volume() {
		Fl::remove_timeout(volume_refresh, this);
		if(popup) Fl::remove_timeout(popup_reopen_allowed, popup.get());
	}

	void refresh(void) { query(); update_view(); }
	void set_level(int percent);
	void change_level(int delta);
	void toggle_mute(void);
	void open_mixer(void);
	int handle(int e);
	void draw(void) {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

int VolumePopup::handle(int e) {
	if(e == FL_KEYBOARD && Fl::event_key() == FL_Escape) {
		hide();
		return 1;
	}

	int ret = Fl_Double_Window::handle(e);

	/* the wheel anywhere in the popup changes the volume, as on the applet */
	if(!ret && e == FL_MOUSEWHEEL && Fl::event_dy() != 0) {
		applet->change_level(Fl::event_dy() < 0 ? VOLUME_STEP : -VOLUME_STEP);
		return 1;
	}
	return ret;
}

/* the popup is closed: the applet keeps its shade only if the pointer is still over it */
static void applet_popup_closed(Volume *v) {
	if(Fl::belowmouse() != v) {
		v->color(FL_BACKGROUND_COLOR);
		v->redraw();
	}
}

static void slider_cb(Fl_Widget *w, void *o) {
	((Volume*)o)->set_level((int)((Fl_Slider*)w)->value());
}

static void mute_cb(Fl_Widget *, void *o) {
	((Volume*)o)->toggle_mute();
}

static void mixer_cb(Fl_Widget *, void *o) {
	VolumePopup *p = (VolumePopup*)o;
	p->hide();
	p->applet->open_mixer();
}

VolumePopup::VolumePopup(Volume *a) : Fl_Double_Window(POPUP_W, POPUP_H), applet(a), reopen_blocked(false) {
	box(FL_NO_BOX);
	begin();
		new PopupBackground(0, 0, POPUP_W, POPUP_H);
		percent = new Fl_Box(5, 5, POPUP_W - 10, 20);
		slider = new VolumeSlider((POPUP_W - 20) / 2, 28, 20, POPUP_H - 28 - 65);
		slider->type(FL_VERT_NICE_SLIDER);
		slider->bounds(100, 0);
		slider->step(1);
		slider->callback(slider_cb, a);
		slider->when(FL_WHEN_CHANGED);
		mute = new Fl_Light_Button(5, POPUP_H - 60, POPUP_W - 10, 25, _("Mute"));
		mute->callback(mute_cb, a);
		mixer = new Fl_Button(5, POPUP_H - 30, POPUP_W - 10, 25, _("Mixer..."));
		mixer->callback(mixer_cb, this);
	end();
	clear_border();
	/*
	 * A popup (xdg_popup) of the panel, placed relative to it. FLTK treats every popup
	 * marked as a menu window as one of its own menus, so this one is a tooltip-kind popup.
	 */
	set_tooltip_window();
	set_flag(POPUP);
}

static void volume_refresh(void *o) {
	((Volume*)o)->refresh();
	Fl::repeat_timeout(UPDATE_INTERVAL, volume_refresh, o);
}

Volume::Volume() : Fl_Box(0, 0, 30, 25), backend(BACKEND_NONE), level(-1), muted(false), icon_name(NULL), tip_idx(0) {
	box(FL_FLAT_BOX);
	tips[0][0] = tips[1][0] = '\0';
	tip = tips[0];

	if(have_program("wpctl"))
		backend = BACKEND_WPCTL;
	else if(have_program("pactl"))
		backend = BACKEND_PACTL;

	/* no sound server tool: take no room in the panel */
	if(backend == BACKEND_NONE) {
		hide();
		return;
	}

	refresh();
}

void Volume::query(void) {
	char buf[256];
	level = -1;
	muted = false;

	if(backend == BACKEND_WPCTL) {
		/* "Volume: 0.45" or "Volume: 0.45 [MUTED]" */
		if(!read_command("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null", buf, sizeof(buf)))
			return;

		const char *p = strstr(buf, "Volume:");
		if(!p) return;

		level = (int)lround(strtod(p + 7, NULL) * 100.0);
		muted = strstr(buf, "[MUTED]") != NULL;
	} else if(backend == BACKEND_PACTL) {
		/* "Volume: front-left: 29491 /  45% / -20.81 dB,   front-right: ..." */
		if(!read_command("pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null", buf, sizeof(buf)))
			return;

		char *pct = strchr(buf, '%');
		if(!pct) return;

		/* walk back to the start of the number before '%' */
		char *start = pct;
		while(start > buf && start[-1] >= '0' && start[-1] <= '9')
			start--;
		level = atoi(start);

		/* "Mute: yes" */
		if(read_command("pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null", buf, sizeof(buf)))
			muted = strstr(buf, "yes") != NULL;
	}
}

/* whether text fits on one line in the tooltip window tw, as Fl_Tooltip draws it */
static bool tooltip_fits(const char *text, Fl_Window *tw) {
	int ww = 0, hh = 0;
	fl_font(Fl_Tooltip::font(), Fl_Tooltip::size());
	fl_measure(text, ww, hh, 0);
	return ww + Fl_Tooltip::margin_width() * 2 <= tw->w() &&
	       hh + Fl_Tooltip::margin_height() * 2 <= tw->h();
}

void Volume::update_view(void) {
	const char *name;

	/* the new text goes to the buffer that is not shown (see tips) */
	char *next = tips[1 - tip_idx];

	if(level < 0) {
		name = "audio-volume-muted";
		snprintf(next, sizeof(tips[0]), "%s", _("No sound output"));
	} else {
		if(muted || level == 0)
			name = "audio-volume-muted";
		else if(level < 34)
			name = "audio-volume-low";
		else if(level < 67)
			name = "audio-volume-medium";
		else
			name = "audio-volume-high";

		if(muted)
			snprintf(next, sizeof(tips[0]), _("Volume: %i%% (muted)"), level);
		else
			snprintf(next, sizeof(tips[0]), _("Volume: %i%%"), level);

		/*
		 * Pad with figure spaces (U+2007, as wide as a digit) as if the level had three
		 * digits, plus one for digits of different widths: a shown tooltip then keeps its
		 * size, and stays open, while the wheel changes the level.
		 */
		int pad = 1 + (level < 10 ? 2 : (level < 100 ? 1 : 0));
		for(int i = 0; i < pad && strlen(next) + 3 < sizeof(tips[0]); i++)
			strcat(next, "\xe2\x80\x87");
	}

	if(strcmp(next, tip) != 0) {
		Fl_Window *tw = Fl_Tooltip::current_window();
		bool shown = Fl_Tooltip::current() == this && tw && tw->visible();

		if(shown && tooltip_fits(next, tw)) {
			/*
			 * The tooltip draws the text from our buffer: when the new text fits in its
			 * size, the text is changed in place and the tooltip stays open.
			 */
			strcpy(tip, next);
			tw->redraw();
		} else {
			/* another size: show the tooltip again from the other buffer */
			tip_idx = 1 - tip_idx;
			tip = next;
			tooltip(tip);
			if(Fl_Tooltip::current() == this)
				Fl_Tooltip::enter_area(this, x(), y(), w(), h(), tip);
		}
	}

	if(popup && popup->shown()) {
		/* do not fight the user while the slider is dragged */
		if(level >= 0 && Fl::pushed() != popup->slider)
			popup->slider->value(level);
		popup->percent->copy_label(level >= 0 ? tip + (strchr(tip, ':') ? (strchr(tip, ':') - tip) + 2 : 0) : tip);
		popup->mute->value(muted ? 1 : 0);
	}

	/* reload the icon only when it changes */
	if(name != icon_name && IconLoader::inited()) {
		icon_name = name;
		IconLoader::set(this, name, ICON_SIZE_SMALL);
	}

	redraw();
}

bool Volume::run_command(const char *wpctl_args, const char *pactl_args) {
	char cmd[128];

	if(backend == BACKEND_WPCTL)
		snprintf(cmd, sizeof(cmd), "wpctl %s >/dev/null 2>&1", wpctl_args);
	else
		snprintf(cmd, sizeof(cmd), "pactl %s >/dev/null 2>&1", pactl_args);

	/* short, fixed commands; waiting for them keeps the icon in step with the change */
	if(system(cmd) != 0)
		return false;

	refresh();
	return true;
}

void Volume::set_level(int percent) {
	char wa[64], pa[64];

	if(percent < 0) percent = 0;
	if(percent > 100) percent = 100;

	snprintf(wa, sizeof(wa), "set-volume @DEFAULT_AUDIO_SINK@ %i%%", percent);
	snprintf(pa, sizeof(pa), "set-sink-volume @DEFAULT_SINK@ %i%%", percent);
	run_command(wa, pa);
}

void Volume::change_level(int delta) {
	/* a known level gives exact steps and keeps the volume within 0..100% with both tools */
	if(level >= 0) {
		set_level(level + delta);
		return;
	}

	char wa[64], pa[64];
	snprintf(wa, sizeof(wa), "set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ %i%%%c", abs(delta), delta > 0 ? '+' : '-');
	snprintf(pa, sizeof(pa), "set-sink-volume @DEFAULT_SINK@ %c%i%%", delta > 0 ? '+' : '-', abs(delta));
	run_command(wa, pa);
}

void Volume::toggle_mute(void) {
	run_command("set-mute @DEFAULT_AUDIO_SINK@ toggle", "set-sink-mute @DEFAULT_SINK@ toggle");
}

void Volume::open_mixer(void) {
	const char *mixer = find_mixer();
	if(mixer)
		run_async("%s", mixer);
}

void Volume::show_popup(void) {
	if(!popup) {
		Fl_Group *cur = Fl_Group::current();
		Fl_Group::current(NULL);
		popup = std::make_unique<VolumePopup>(this);
		Fl_Group::current(cur);
		if(!find_mixer())
			popup->mixer->deactivate();
	}

	if(popup->shown()) {
		popup->hide();
		return;
	}

	if(popup->reopen_blocked)
		return;

	/*
	 * Position relative to the panel window: centered above the applet. The compositor
	 * moves the popup into the screen (below the applet when the panel is at the top).
	 */
	int px = x() + w() / 2 - POPUP_W / 2;
	int py = applet_popup_y(this, POPUP_H);
	if(px < 0) px = 0;

	popup->position(px, py);
	popup->show();
	refresh();
}

int Volume::handle(int e) {
	/* like Cinnamon: the applet stays shaded while its popup is open */
	if(e == FL_LEAVE && popup && popup->shown())
		return 1;
	if(applet_hover_handle(this, e))
		return 1;

	switch(e) {
		case FL_SHOW: {
			int ret = Fl_Box::handle(e);
			Fl::remove_timeout(volume_refresh, this);
			Fl::add_timeout(UPDATE_INTERVAL, volume_refresh, this);
			return ret;
		}

		case FL_HIDE:
			Fl::remove_timeout(volume_refresh, this);
			break;

		case FL_PUSH:
			return 1;

		/* reachable with Tab: Enter opens the popup, + and - change the level, M mutes */
		case FL_FOCUS:
		case FL_UNFOCUS:
			if(!Fl::visible_focus()) break;
			redraw();
			return 1;
		case FL_KEYBOARD:
			if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				show_popup();
				return 1;
			}
			if(Fl::event_key() == 'm') {
				toggle_mute();
				return 1;
			}
			if(Fl::event_text()[0] == '+' || Fl::event_text()[0] == '-') {
				change_level(Fl::event_text()[0] == '+' ? VOLUME_STEP : -VOLUME_STEP);
				return 1;
			}
			break;

		case FL_RELEASE:
			if(Fl::event_button() == FL_LEFT_MOUSE)
				show_popup();
			else if(Fl::event_button() == FL_MIDDLE_MOUSE)
				toggle_mute();
			else
				open_mixer();
			return 1;

		case FL_MOUSEWHEEL:
			/* wheel up (negative dy) raises the volume */
			if(Fl::event_dy() < 0)
				change_level(VOLUME_STEP);
			else if(Fl::event_dy() > 0)
				change_level(-VOLUME_STEP);
			return 1;
	}

	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Volume,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Volume applet",
 "0.1",
 "empty",
 "EDE Authors"
)
