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
 * Mouse wheel changes the volume, left click toggles mute, right click opens a mixer
 * (pavucontrol) if one is installed. The sound server is driven through its command line tool,
 * so it works the same with PipeWire (wpctl) and PulseAudio (pactl, also provided by
 * pipewire-pulse); with neither installed the applet hides itself.
 */

#include "Applet.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <edelib/IconLoader.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(run_async)

#define UPDATE_INTERVAL 2.0
#define VOLUME_STEP     "5%"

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
	FILE *f = popen(cmd, "r");
	if(!f) return false;

	bool ok = fgets(buf, (int)sz, f) != NULL;
	pclose(f);
	return ok;
}

static void volume_refresh(void *o);

class Volume : public Fl_Box {
private:
	VolumeBackend backend;
	int  level;  /* percent, -1 when unknown */
	bool muted;
	const char *icon_name;
	char tip[64];

	void query(void);
	void update_view(void);
	void run_and_refresh(const char *wpctl_args, const char *pactl_args);
public:
	Volume();
	~Volume() { Fl::remove_timeout(volume_refresh, this); }

	void refresh(void) { query(); update_view(); }
	int handle(int e);
};

static void volume_refresh(void *o) {
	((Volume*)o)->refresh();
	Fl::repeat_timeout(UPDATE_INTERVAL, volume_refresh, o);
}

Volume::Volume() : Fl_Box(0, 0, 30, 25), backend(BACKEND_NONE), level(-1), muted(false), icon_name(NULL) {
	box(FL_FLAT_BOX);
	tip[0] = '\0';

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

void Volume::update_view(void) {
	const char *name;

	if(level < 0) {
		name = "audio-volume-muted";
		snprintf(tip, sizeof(tip), "%s", _("No sound output"));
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
			snprintf(tip, sizeof(tip), _("Volume: %i%% (muted)"), level);
		else
			snprintf(tip, sizeof(tip), _("Volume: %i%%"), level);
	}

	tooltip(tip);

	/* reload the icon only when it changes */
	if(name != icon_name && IconLoader::inited()) {
		icon_name = name;
		IconLoader::set(this, name, ICON_SIZE_SMALL);
	}

	redraw();
}

void Volume::run_and_refresh(const char *wpctl_args, const char *pactl_args) {
	char cmd[128];

	if(backend == BACKEND_WPCTL)
		snprintf(cmd, sizeof(cmd), "wpctl %s >/dev/null 2>&1", wpctl_args);
	else
		snprintf(cmd, sizeof(cmd), "pactl %s >/dev/null 2>&1", pactl_args);

	/* short, fixed commands; waiting for them keeps the icon in step with the change */
	if(system(cmd) != 0)
		return;

	refresh();
}

int Volume::handle(int e) {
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

		case FL_RELEASE:
			if(Fl::event_button() == FL_LEFT_MOUSE) {
				run_and_refresh("set-mute @DEFAULT_AUDIO_SINK@ toggle", "set-sink-mute @DEFAULT_SINK@ toggle");
			} else if(have_program("pavucontrol")) {
				run_async("pavucontrol");
			}
			return 1;

		case FL_MOUSEWHEEL:
			/* wheel up (negative dy) raises the volume; wpctl is limited to 100% */
			if(Fl::event_dy() < 0) {
				/* pactl has no upper limit of its own */
				if(backend == BACKEND_PACTL && level >= 100)
					return 1;
				run_and_refresh("set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ " VOLUME_STEP "+",
								"set-sink-volume @DEFAULT_SINK@ +" VOLUME_STEP);
			} else if(Fl::event_dy() > 0)
				run_and_refresh("set-volume @DEFAULT_AUDIO_SINK@ " VOLUME_STEP "-",
								"set-sink-volume @DEFAULT_SINK@ -" VOLUME_STEP);
			return 1;
	}

	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Volume,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Volume applet",
 "0.1",
 "empty",
 "EDE Authors"
)
