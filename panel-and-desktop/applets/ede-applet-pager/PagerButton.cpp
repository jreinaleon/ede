// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <FL/fl_draw.H>
#include <edelib/Debug.h>
#include "PagerButton.h"

PagerButton::~PagerButton() {
	if(ttip)
		free(ttip);
}

void PagerButton::set_workspace_label(int l) {
	wlabel = l;

	char buf[6];
	snprintf(buf, sizeof(buf), "%i", l);
	copy_label(buf);
}

void PagerButton::copy_tooltip(const char *t) {
	E_RETURN_IF_FAIL(t != NULL);

	if(ttip) 
		free(ttip);

	ttip = strdup(t);
	tooltip(ttip);
}

/* the number must be readable with any colour scheme, also one that changes while running */
void PagerButton::draw(void) {
	labelcolor(fl_contrast(selected ? FL_BLACK : FL_GRAY, color()));
	Fl_Button::draw();
}

void PagerButton::select_it(int i) {
	if(i) {
		color((Fl_Color)44);
		selected = true;
	} else {
		color((Fl_Color)33);
		selected = false;
	}

	redraw();
}
