// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Applet.h"

#include <string.h>
#include <vector>
#include <FL/Fl_Group.H>
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <edelib/Debug.h>

#include "PagerButton.h"
#include "WaylandWorkspaces.h"


class Pager : public Fl_Group {
public:
	Pager();
	~Pager();
	void init_workspace_boxes(void);
	void workspaces_changed(void);
};

static void box_cb(PagerButton *pb, void *p) {
	/* because workspaces in button labels are increased */
	wl_workspaces_activate(pb->get_workspace_label() - 1);
}

static void workspaces_changed_cb(void *p) {
	((Pager*)p)->workspaces_changed();
}

Pager::Pager() : Fl_Group(0, 0, 25, 25, NULL) { 
	box(FL_DOWN_BOX);
	/* we will explicitly add elements */
	end();

	/* the compositor's workspaces (ext-workspace-v1); without the protocol the pager hides */
	wl_workspaces_start(workspaces_changed_cb, this);
	init_workspace_boxes();
}

Pager::~Pager() {
	wl_workspaces_stop();
}

/* the compositor added, removed, renamed or switched workspaces */
void Pager::workspaces_changed(void) {
	clear();
	init_workspace_boxes();
	if(parent())
		EDE_PANEL_APPLET_RELAYOUT(this);
	redraw();
}

void Pager::init_workspace_boxes(void) {
	int X, Y, H;

	/* prepare the sizes */
	X = x() + Fl::box_dx(box());
	Y = y() + Fl::box_dy(box());
	H = h() - Fl::box_dh(box());

	std::vector<WlWorkspace> wlws = wl_workspaces_list();
	int nworkspaces = (int)wlws.size();
	int curr_workspace = -1;
	for(int i = 0; i < nworkspaces; i++)
		if(wlws[i].active) curr_workspace = i;

	/*
	 * With one workspace there is nothing to switch, and without ext-workspace-v1 nothing
	 * to show: the applet takes no room and the window list gets it.
	 */
	if(nworkspaces <= 1) {
		size(0, h());
		hide();
		return;
	}

	show();

	/* 
	 * Resize group before childs, or they will be resized too, messing things up.
	 * Here, each child is 25px wide plus 1px for delimiter between the childs .
	 */
	int gw = nworkspaces * (25 + 1);
	gw += Fl::box_dw(box());
	/* last child do not ends with 1px wide delimiter */
	gw -= 1;

	size(gw, h());

	for(int i = 0; i < nworkspaces; i++) {
		/* let box width be fixed */
		PagerButton *bx = new PagerButton(X, Y, 25, H);
		bx->box(FL_FLAT_BOX);

		if(i == curr_workspace)
			bx->select_it(1);
		else
			bx->select_it(0);

		/* workspaces are started from 0 */
		bx->set_workspace_label(i + 1);

		bx->copy_tooltip(wlws[i].name.c_str());

		bx->callback((Fl_Callback*)box_cb, this);

		add(bx);
		/* position for the next box */
		X = bx->x() + bx->w() + 1;
	}

}

EDE_PANEL_APPLET_EXPORT (
 Pager, 
 EDE_PANEL_APPLET_OPTION_ALIGN_LEFT,
 "Desktop switcher",
 "0.1",
 "empty",
 "Sanel Zukan"
)
