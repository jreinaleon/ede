// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Screen brightness applet for ede-panel, through brightnessctl (edelib/Backlight.h).
 * The level is in the tooltip; the wheel changes it in steps and a click opens a popup with a
 * slider. With no brightnessctl or no backlight device the applet hides itself.
 */

#include <edelib/Rounded.h>
#include "Applet.h"
#include "AppletHover.h"

#include <memory>
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_draw.H>
#include <stdio.h>
#include <string.h>

#include <edelib/Backlight.h>
#include <edelib/IconLoader.h>
#include <edelib/Nls.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(backlight_read)
EDELIB_NS_USING(backlight_set)
EDELIB_NS_USING(backlight_change)

/* the brightness can also change from the keys or another program */
#define UPDATE_INTERVAL 2.0
#define BRIGHTNESS_STEP 5
#define POPUP_W         60
#define POPUP_H         170

static void brightness_refresh(void *o);
static void popup_reopen_allowed(void *o);
class Brightness;
static void applet_popup_closed(Brightness *b);

/* slider that moves in steps on the mouse wheel, like the applet icon */
class BrightnessSlider : public Fl_Slider {
public:
	BrightnessSlider(int X, int Y, int W, int H) : Fl_Slider(X, Y, W, H) { }
	int handle(int e) {
		if(e == FL_MOUSEWHEEL) {
			if(Fl::event_dy() == 0) return 1;
			/* 100 is at the top; wheel up raises the brightness */
			value(clamp(value() - Fl::event_dy() * BRIGHTNESS_STEP));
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
class BrightnessPopup : public Fl_Double_Window, public edelib::RoundedPopup {
public:
	Brightness       *applet;
	BrightnessSlider *slider;
	Fl_Box           *percent;
	bool              reopen_blocked;

	BrightnessPopup(Brightness *a);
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
	((BrightnessPopup*)o)->reopen_blocked = false;
}

class Brightness : public Fl_Box {
private:
	int  level; /* percent */
	/*
	 * Two buffers used in turn: FLTK tells tooltips apart by the address of their text,
	 * so a new level must come in another buffer for a shown tooltip to be updated.
	 */
	char tips[2][64];
	int  tip_idx;
	bool icon_set;
	std::unique_ptr<BrightnessPopup> popup;

	void update_view(void);
	void show_popup(void);
public:
	Brightness();
	~Brightness() {
		Fl::remove_timeout(brightness_refresh, this);
		if(popup) Fl::remove_timeout(popup_reopen_allowed, popup.get());
	}

	void refresh(void) {
		if(backlight_read(level))
			update_view();
	}
	void set_level(int percent) {
		backlight_set(percent);
		refresh();
	}
	void change_level(int delta) {
		backlight_change(delta);
		refresh();
	}
	int handle(int e);
	void draw(void) {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

int BrightnessPopup::handle(int e) {
	if(e == FL_KEYBOARD && Fl::event_key() == FL_Escape) {
		hide();
		return 1;
	}

	int ret = Fl_Double_Window::handle(e);

	/* the wheel anywhere in the popup changes the brightness, as on the applet */
	if(!ret && e == FL_MOUSEWHEEL && Fl::event_dy() != 0) {
		applet->change_level(Fl::event_dy() < 0 ? BRIGHTNESS_STEP : -BRIGHTNESS_STEP);
		return 1;
	}
	return ret;
}

/* the popup is closed: the applet keeps its shade only if the pointer is still over it */
static void applet_popup_closed(Brightness *b) {
	if(Fl::belowmouse() != b) {
		b->color(FL_BACKGROUND_COLOR);
		b->redraw();
	}
}

static void slider_cb(Fl_Widget *w, void *o) {
	((Brightness*)o)->set_level((int)((Fl_Slider*)w)->value());
}

BrightnessPopup::BrightnessPopup(Brightness *a) : Fl_Double_Window(POPUP_W, POPUP_H), applet(a), reopen_blocked(false) {
	box(FL_NO_BOX);
	begin();
		new PopupBackground(0, 0, POPUP_W, POPUP_H);
		percent = new Fl_Box(5, 5, POPUP_W - 10, 20);
		slider = new BrightnessSlider((POPUP_W - 20) / 2, 28, 20, POPUP_H - 36);
		slider->type(FL_VERT_NICE_SLIDER);
		slider->bounds(100, 1);
		slider->step(1);
		slider->callback(slider_cb, a);
		slider->when(FL_WHEN_CHANGED);
	end();
	clear_border();
	/*
	 * A popup (xdg_popup) of the panel, placed relative to it. FLTK treats every popup
	 * marked as a menu window as one of its own menus, so this one is a tooltip-kind popup.
	 */
	set_tooltip_window();
	set_flag(POPUP);
}

static void brightness_refresh(void *o) {
	((Brightness*)o)->refresh();
	Fl::repeat_timeout(UPDATE_INTERVAL, brightness_refresh, o);
}

Brightness::Brightness() : Fl_Box(0, 0, 30, 25), level(0), tip_idx(0), icon_set(false) {
	box(FL_FLAT_BOX);
	tips[0][0] = tips[1][0] = '\0';

	/* nothing to control: take no room in the panel */
	if(!backlight_read(level)) {
		hide();
		return;
	}

	update_view();
}

void Brightness::update_view(void) {
	char *next = tips[1 - tip_idx];
	snprintf(next, sizeof(tips[0]), _("Brightness: %i%%"), level);

	/*
	 * Pad with figure spaces (U+2007, as wide as a digit) as if the level had three digits:
	 * a shown tooltip then keeps its size while the wheel changes the level.
	 */
	for(int i = level < 10 ? 2 : (level < 100 ? 1 : 0); i > 0 && strlen(next) + 3 < sizeof(tips[0]); i--)
		strcat(next, "\xe2\x80\x87");

	if(strcmp(next, tips[tip_idx]) != 0) {
		tip_idx = 1 - tip_idx;
		tooltip(next);
		if(Fl_Tooltip::current() == this)
			Fl_Tooltip::enter_area(this, x(), y(), w(), h(), next);
	}

	if(popup && popup->shown()) {
		/* do not fight the user while the slider is dragged */
		if(Fl::pushed() != popup->slider)
			popup->slider->value(level);
		char text[8];
		snprintf(text, sizeof(text), "%i%%", level);
		popup->percent->copy_label(text);
		popup->redraw();
	}

	if(!icon_set && IconLoader::inited()) {
		icon_set = true;
		IconLoader::set(this, "display-brightness", ICON_SIZE_SMALL);
	}

	redraw();
}

void Brightness::show_popup(void) {
	if(!popup) {
		Fl_Group *cur = Fl_Group::current();
		Fl_Group::current(NULL);
		popup = std::make_unique<BrightnessPopup>(this);
		Fl_Group::current(cur);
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

int Brightness::handle(int e) {
	/* the applet stays shaded while its popup is open */
	if(e == FL_LEAVE && popup && popup->shown())
		return 1;
	if(applet_hover_handle(this, e))
		return 1;

	switch(e) {
		case FL_SHOW: {
			int ret = Fl_Box::handle(e);
			Fl::remove_timeout(brightness_refresh, this);
			Fl::add_timeout(UPDATE_INTERVAL, brightness_refresh, this);
			return ret;
		}

		case FL_HIDE:
			Fl::remove_timeout(brightness_refresh, this);
			break;

		case FL_PUSH:
			return 1;

		/* reachable with Tab: Enter opens the popup, + and - change the brightness */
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
			if(Fl::event_text()[0] == '+' || Fl::event_text()[0] == '-') {
				change_level(Fl::event_text()[0] == '+' ? BRIGHTNESS_STEP : -BRIGHTNESS_STEP);
				return 1;
			}
			break;

		case FL_RELEASE:
			if(Fl::event_button() == FL_LEFT_MOUSE)
				show_popup();
			return 1;

		case FL_MOUSEWHEEL:
			/* wheel up (negative dy) raises the brightness */
			if(Fl::event_dy() < 0)
				change_level(BRIGHTNESS_STEP);
			else if(Fl::event_dy() > 0)
				change_level(-BRIGHTNESS_STEP);
			return 1;
	}

	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Brightness,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Brightness applet",
 "0.1",
 "empty",
 "EDE Authors"
)
