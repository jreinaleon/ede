// SPDX-FileCopyrightText: 2012-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012-2013 Sanel Zukan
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

#include <FL/Fl_Box.H>
#include "Applet.h"
#include <edelib/Nls.h>

#if defined(linux)
#include <sys/sysinfo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <edelib/Handle.h>
#include <edelib/Util.h>

#define UPDATE_INTERVAL 2.0f
#define STR_CMP(first, second, n) (strncmp(first, second, n) == 0)

static void mem_timeout_cb(void *d);

class MemMonitor : public Fl_Box {
private:
	int mem_usedp, swap_usedp;
public:
	MemMonitor() : Fl_Box(0, 0, 45, 25), mem_usedp(0), swap_usedp(0) {
		box(FL_THIN_DOWN_BOX);
		update_status();
	}

	~MemMonitor() override { Fl::remove_timeout(mem_timeout_cb, this); }

	void update_status(void);
	void draw(void);
	int  handle(int e);
};

inline int height_from_perc(int perc, int h) {
	return (perc * h) / 100;
}

static void mem_timeout_cb(void *d) {
	((MemMonitor*)d)->update_status();
	Fl::repeat_timeout(UPDATE_INTERVAL, mem_timeout_cb, d);
}

/* kB of memory the kernel says is available to programs (free plus reclaimable cache), or -1 */
static long mem_available_kb(void) {
	edelib::FileHandle f(fopen("/proc/meminfo", "re"));
	if(!f) return -1;

	char line[128];
	long val = -1;

	while(fgets(line, sizeof(line), f.get())) {
		if(STR_CMP(line, "MemAvailable:", 13)) {
			val = strtol(line + 13, NULL, 10);
			break;
		}
	}

	return val;
}

static int used_percent(double total, double free) {
	if(total <= 0) return 0; /* e.g. no swap at all */

	int p = 100 - (int)lround((free / total) * 100.0);
	return p < 0 ? 0 : (p > 100 ? 100 : p);
}

void MemMonitor::update_status(void) {
	struct sysinfo sys;
	if(sysinfo(&sys) != 0) return;

	double unit = (double)sys.mem_unit;
	double mem_total = sys.totalram * unit, swap_total = sys.totalswap * unit;
	double swap_free = sys.freeswap * unit;

	/* freeram leaves out the page cache, so memory looked almost full all the time */
	long avail_kb = mem_available_kb();
	double mem_free = avail_kb >= 0 ? avail_kb * 1024.0 : (sys.freeram + sys.bufferram) * unit;

	mem_usedp  = used_percent(mem_total, mem_free);
	swap_usedp = used_percent(swap_total, swap_free);

	static char tip[100];
	snprintf(tip, sizeof(tip), _("Memory used: %i%%\nSwap used: %i%%"), mem_usedp, swap_usedp);
	tooltip(tip);

	redraw();
}

void MemMonitor::draw(void) {
	draw_box();
	int W, W2, H, X, Y, mh, sh;

	W = w() - Fl::box_dw(box());
	H = h() - Fl::box_dh(box());
	X = x() + Fl::box_dx(box());
	Y = y() + Fl::box_dy(box());
	W2 = W / 2;

	mh = height_from_perc(mem_usedp, H);
	sh = height_from_perc(swap_usedp, H);

	fl_rectf(X, Y + H - mh, W2, mh, (Fl_Color)fl_rgb_color(166, 48, 48));
	fl_rectf(X + W2, Y + H - sh, W2, sh, (Fl_Color)fl_rgb_color(54, 136, 79));

	/* the used memory as text over the bars, like the CPU monitor: low values left no visible bar */
	char txt[8];
	snprintf(txt, sizeof(txt), "%i%%", mem_usedp);
	fl_font(labelfont(), labelsize());
	fl_color(labelcolor());
	fl_draw(txt, X, Y, W, H, FL_ALIGN_CENTER);
}

int MemMonitor::handle(int e) {
	switch(e) {
		case FL_SHOW: {
			int ret = Fl_Box::handle(e);
			Fl::add_timeout(UPDATE_INTERVAL, mem_timeout_cb, this);
			return ret;
		}

		case FL_HIDE:
			Fl::remove_timeout(mem_timeout_cb);
			/* fallthrough */
	}

	return Fl_Box::handle(e);
}

#else 

class MemMonitor : public Fl_Box {
public:
	MemMonitor() : Fl_Box(0, 0, 45, 25) {
		box(FL_THIN_DOWN_BOX);
		label("n/a");
		tooltip(_("Memory information not available for this platform"));
	}
};

#endif /* linux */

EDE_PANEL_APPLET_EXPORT (
 MemMonitor, 
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Memory monitor",
 "0.2",
 "empty",
 "Sanel Zukan"
)
