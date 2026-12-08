#include "Applet.h"

#include <string.h>
#include <vector>
#include <FL/Fl_Group.H>
#include <FL/Fl.H>
#include <FL/platform.H>
#include <FL/fl_ask.H>
#include <edelib/Debug.h>
#include <edelib/Netwm.h>

#include "PagerButton.h"
#include "WaylandWorkspaces.h"
#include "Panel.h"

EDELIB_NS_USING(netwm_workspace_change)
EDELIB_NS_USING(netwm_workspace_get_current)
EDELIB_NS_USING(netwm_workspace_get_count)
EDELIB_NS_USING(netwm_workspace_get_names)
EDELIB_NS_USING(netwm_workspace_free_names)
EDELIB_NS_USING(netwm_callback_add)
EDELIB_NS_USING(netwm_callback_remove)
EDELIB_NS_USING(NETWM_CHANGED_CURRENT_WORKSPACE)

class Pager : public Fl_Group {
private:
	bool wayland; /* workspaces come from ext-workspace-v1 */
public:
	Pager();
	~Pager();
	void init_workspace_boxes(void);
	void workspace_changed(void);
	void wayland_changed(void);
	bool from_wayland(void) { return wayland; }
};

static void box_cb(PagerButton *pb, void *p) {
	/* because workspaces in button labels are increased */
	int s = pb->get_workspace_label() - 1;

	if(((Pager*)p)->from_wayland())
		wl_workspaces_activate(s);
	else
		netwm_workspace_change(s);
}

static void wayland_changed_cb(void *p) {
	((Pager*)p)->wayland_changed();
}

static void net_event_cb(int action, Window xid, void *data) {
	E_RETURN_IF_FAIL(data != NULL);

	if(action == NETWM_CHANGED_CURRENT_WORKSPACE) {
		Pager *p = (Pager*)data;
		p->workspace_changed();
	}
}

Pager::Pager() : Fl_Group(0, 0, 25, 25, NULL) { 
	box(FL_DOWN_BOX);
	/* we will explicitly add elements */
	end();

	/* the compositor's workspaces when it has ext-workspace-v1 (Wayland), else EWMH */
	wayland = wl_workspaces_start(wayland_changed_cb, this);

	init_workspace_boxes();
	if(!wayland)
		netwm_callback_add(net_event_cb, this);
}

Pager::~Pager() {
	if(wayland)
		wl_workspaces_stop();
	else
		netwm_callback_remove(net_event_cb);
}

/* the compositor added, removed, renamed or switched workspaces */
void Pager::wayland_changed(void) {
	clear();
	init_workspace_boxes();
	if(parent())
		EDE_PANEL_GET_PANEL_OBJECT(this)->relayout();
	redraw();
}

void Pager::init_workspace_boxes(void) {
	int X, Y, H;

	/* prepare the sizes */
	X = x() + Fl::box_dx(box());
	Y = y() + Fl::box_dy(box());
	H = h() - Fl::box_dh(box());

	int  nworkspaces, curr_workspace;
	char **names = 0;
	int nnames = 0;
	std::vector<WlWorkspace> wlws;

	if(wayland) {
		wlws = wl_workspaces_list();
		nworkspaces = (int)wlws.size();
		curr_workspace = -1;
		for(int i = 0; i < nworkspaces; i++)
			if(wlws[i].active) curr_workspace = i;
	} else if(!fl_display) {
		/* Wayland compositor without ext-workspace-v1: nothing to show */
		nworkspaces = 0;
		curr_workspace = -1;
	} else {
		nworkspaces    = netwm_workspace_get_count();
		curr_workspace = netwm_workspace_get_current();
		nnames         = netwm_workspace_get_names(names);
	}

	/*
	 * Without a window manager that publishes _NET_NUMBER_OF_DESKTOPS (labwc does not do it
	 * for XWayland) the count is -1; show nothing instead of a negative width, which made the
	 * panel layout put the next applet over the previous one.
	 */
	if(nworkspaces <= 0) {
		netwm_workspace_free_names(names);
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

		/* the window manager may name fewer workspaces than it has */
		if(wayland)
			bx->copy_tooltip(wlws[i].name.c_str());
		else if(names && i < nnames)
			bx->copy_tooltip(names[i]);

		bx->callback((Fl_Callback*)box_cb, this);

		add(bx);
		/* position for the next box */
		X = bx->x() + bx->w() + 1;
	}

	netwm_workspace_free_names(names);
}

void Pager::workspace_changed(void) {
	int c = netwm_workspace_get_current();
	E_RETURN_IF_FAIL(c >= 0);
	E_RETURN_IF_FAIL(c < children());

	PagerButton *pb;

	for(int i = 0; i < children(); i++) {
		pb = (PagerButton*)child(i);
		pb->select_it(0);
	}

	pb = (PagerButton*)child(c);
	pb->select_it(1);
}

EDE_PANEL_APPLET_EXPORT (
 Pager, 
 EDE_PANEL_APPLET_OPTION_ALIGN_LEFT,
 "Desktop switcher",
 "0.1",
 "empty",
 "Sanel Zukan"
)
