// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef EDE_PANEL_DROPDOWN_H
#define EDE_PANEL_DROPDOWN_H

#include <edelib/Rounded.h>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <vector>

class Panel;

/*
 * The panel's drop-down: the applets that do not stay in the panel, in a column next to
 * the arrow button. It is a layer surface of its own; the applet widgets move into it.
 */
class DropDown : public Fl_Double_Window, public edelib::RoundedPopup {
private:
	Panel *panel;
	int    idle_ticks;

	static void close_cb(void *data);
public:
	DropDown(Panel *p);
	~DropDown();

	/* sizes the column for these applets, which must already be its children */
	void arrange(const std::vector<Fl_Widget*> &applets);
	/* shows it at 'edge' from the screen's top or bottom and 'right' from its right side */
	void open(bool top, int edge, int right);
	void close(void);
	/* moves an open drop-down, e.g. after its contents changed */
	void place(bool top, int edge, int right);
	int  handle(int e) override;
};

/* the arrow in the panel that opens and closes the drop-down */
class DropButton : public Fl_Button {
public:
	DropButton();
	/* the arrow points away from the panel's screen edge */
	void direction(bool top);
};

#endif
