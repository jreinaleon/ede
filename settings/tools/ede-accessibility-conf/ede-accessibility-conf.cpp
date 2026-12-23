// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-accessibility-conf: screen reader (Orca), accessibility keys and magnifier of the EDE
 * compositor, and the frame that shows the keyboard focus.
 *
 * ede-accessibility-conf                                    the settings window
 * ede-accessibility-conf --screen-reader on|off|toggle      turn Orca on or off (saved)
 * ede-accessibility-conf --screen-reader session            at login: on if it was saved on
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <dirent.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hor_Value_Slider.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Handle.h>
#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(window_center_on_screen)

extern char **environ;

#define SCREEN_READER_KEY "accessibility.screen_reader"

/* Starts a program found in PATH, on its own; false if it could not be started. */
static bool start(const std::vector<std::string> &args) {
	std::vector<char *> argv;
	for(const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	argv.push_back(nullptr);

	posix_spawnattr_t attr;
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID);
	pid_t pid;
	int err = posix_spawnp(&pid, argv[0], nullptr, &attr, argv.data(), environ);
	posix_spawnattr_destroy(&attr);
	return err == 0;
}

static bool in_path(const char *name) {
	const char *path = getenv("PATH");
	std::string dirs = path ? path : "/usr/bin:/bin";
	size_t pos = 0;
	while(pos <= dirs.size()) {
		size_t colon = dirs.find(':', pos);
		if(colon == std::string::npos) colon = dirs.size();
		if(colon > pos && access((dirs.substr(pos, colon - pos) + "/" + name).c_str(), X_OK) == 0)
			return true;
		pos = colon + 1;
	}
	return false;
}

/* the screen reader processes of this user */
static std::vector<pid_t> screen_readers(void) {
	std::vector<pid_t> pids;
	edelib::DirHandle proc(opendir("/proc"));
	if(!proc) return pids;
	while(struct dirent *e = readdir(proc.get())) {
		pid_t pid = atoi(e->d_name);
		if(pid <= 0) continue;
		std::string dir = std::string("/proc/") + e->d_name;
		struct stat st;
		if(stat(dir.c_str(), &st) != 0 || st.st_uid != getuid()) continue;
		/* "PID (NAME) STATE ...": a process that ended and waits to be reaped (Z) is gone */
		edelib::FileHandle f(fopen((dir + "/stat").c_str(), "re"));
		if(!f) continue;
		char line[128] = "";
		const char *p = fgets(line, sizeof(line), f.get()) ? strstr(line, " (orca) ") : nullptr;
		if(p && p[8] != 'Z')
			pids.push_back(pid);
	}
	return pids;
}

/* Tells the accessibility bus, so that toolkits build their trees. Best effort. */
static void enable_bus(void) {
	if(in_path("busctl"))
		start({"busctl", "--user", "--quiet", "set-property", "org.a11y.Bus", "/org/a11y/bus",
		       "org.a11y.Status", "IsEnabled", "b", "true"});
}

static bool screen_reader_saved(void) {
	edelib::Db db;
	return db.open_default() && db.get(SCREEN_READER_KEY, "0") == "1";
}

static bool screen_reader_save(bool on) {
	edelib::Db db;
	return db.open_default(true) && db.set(SCREEN_READER_KEY, on ? "1" : "0");
}

/* Starts or stops Orca; false if it had to start and could not. */
static bool screen_reader_run(bool on) {
	if(on) {
		enable_bus();
		return !screen_readers().empty() || (in_path("orca") && start({"orca", "--replace"}));
	}
	for(pid_t pid : screen_readers()) kill(pid, SIGTERM);
	return true;
}

static int screen_reader_command(const std::string &what) {
	bool on;
	if(what == "on") on = true;
	else if(what == "off") on = false;
	else if(what == "toggle") on = screen_readers().empty();
	else if(what == "session") {
		if(!screen_reader_saved()) return 0;
		on = true;
	} else {
		fprintf(stderr, "usage: ede-accessibility-conf [--screen-reader on|off|toggle|session]\n");
		return 2;
	}
	if(what != "session" && !screen_reader_save(on))
		fprintf(stderr, "ede-accessibility-conf: the setting could not be saved\n");
	if(!screen_reader_run(on)) {
		alert(_("The screen reader (Orca) could not be started. Is it installed?"));
		return 1;
	}
	return 0;
}

/* ---- the window ---- */

static AppWindow *win;
static Fl_Check_Button *reader, *sticky, *slow, *bounce, *toggles, *mouse_keys, *focus_frame;
static Fl_Hor_Value_Slider *slow_ms, *bounce_ms, *mouse_speed, *zoom_step;
static bool compositor;

static Fl_Check_Button *check(int y, const char *label, const std::string &value) {
	Fl_Check_Button *c = new Fl_Check_Button(20, y, 400, 25, label);
	c->value(value != "0");
	return c;
}

static Fl_Hor_Value_Slider *slider(int y, const char *label, double min, double max, double step,
                                   double value) {
	Fl_Hor_Value_Slider *s = new Fl_Hor_Value_Slider(20, y, 400, 25, label);
	s->align(FL_ALIGN_TOP_LEFT);
	s->range(min, max);
	s->step(step);
	s->value(value < min ? min : value > max ? max : value);
	return s;
}

static Fl_Box *note(int y, int h, const char *text) {
	Fl_Box *b = new Fl_Box(20, y, 400, h, text);
	b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	return b;
}

static std::string setting(const char *key, const char *fallback) {
	return compositor_setting(key, fallback);
}

static bool set_flag(const char *key, const Fl_Check_Button *c) {
	return compositor_setting_set(key, c->value() ? "1" : "0");
}

static bool set_number(const char *key, double value, int decimals) {
	char text[32];
	snprintf(text, sizeof(text), "%.*f", decimals, value);
	return compositor_setting_set(key, text);
}

static void apply_cb(Fl_Widget *, void *) {
	bool ok = true;
	if(compositor) {
		ok = set_flag("keyboard.sticky_keys", sticky) && ok;
		ok = set_number("keyboard.slow_keys_ms", slow->value() ? slow_ms->value() : 0, 0) && ok;
		ok = set_number("keyboard.bounce_keys_ms", bounce->value() ? bounce_ms->value() : 0, 0) && ok;
		ok = set_flag("keyboard.toggle_notice", toggles) && ok;
		ok = set_flag("keyboard.mouse_keys", mouse_keys) && ok;
		ok = set_number("keyboard.mouse_keys_speed", mouse_speed->value(), 0) && ok;
		ok = set_number("magnifier.step", zoom_step->value(), 1) && ok;
	}
	/* FLTK keeps this one in its own preferences: programs read it when they start */
	Fl::option(Fl::OPTION_VISIBLE_FOCUS, focus_frame->value() != 0);

	/* only what the person changed: Orca may have been started by hand */
	bool want = reader->value() != 0;
	if(want != screen_reader_saved()) {
		ok = screen_reader_save(want) && ok;
		if(!screen_reader_run(want))
			alert(_("The screen reader (Orca) could not be started. Is it installed?"));
	}
	if(!ok)
		alert(_("Some settings could not be applied"));
}

static void ok_cb(Fl_Widget *, void *) {
	apply_cb(nullptr, nullptr);
	win->hide();
}

static void cancel_cb(Fl_Widget *, void *) {
	win->hide();
}

static void advanced_cb(Fl_Widget *, void *) {
	if(!start({"orca", "--setup"}))
		alert(_("The screen reader (Orca) could not be started. Is it installed?"));
}

static void appearance_cb(Fl_Widget *, void *) {
	if(!start({"ede-appearance"}))
		alert(_("The appearance settings could not be opened"));
}

static Fl_Group *tab(const char *label) {
	return new Fl_Group(10, 35, 420, 255, label);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-accessibility-conf");

	if(argc > 1 && strcmp(argv[1], "--screen-reader") == 0)
		return screen_reader_command(argc == 3 ? argv[2] : "");

	if(!edelib::single_instance("ede-accessibility-conf", argc, argv))
		return 0;
	signal(SIGCHLD, SIG_IGN); /* the programs started from here are not waited for */

	compositor = compositor_session();

	win = new AppWindow(440, 340, _("Accessibility"));
	win->begin();
		Fl_Tabs *tabs = new Fl_Tabs(5, 5, 430, 290);
		tabs->begin();
			Fl_Group *seeing = tab(_("Seeing"));
				reader = check(50, _("Screen reader (Orca)"), screen_reader_saved() ? "1" : "0");
				note(80, 40, in_path("orca") ? _("Super+Alt+S turns it on and off at any time.")
				                             : _("Orca is not installed."));
				Fl_Button *advanced = new Fl_Button(20, 125, 200, 25, _("Screen reader options..."));
				advanced->callback(advanced_cb);
				if(!in_path("orca")) advanced->deactivate();

				zoom_step = slider(185, _("Magnifier: how much each step zooms"), 1.1, 4.0, 0.1,
				                   atof(setting("magnifier.step", "1.5").c_str()));
				note(215, 40, _("Super and + or - zoom the screen; Super and 0 go back."));
				if(!compositor) zoom_step->deactivate();
				Fl_Button *looks = new Fl_Button(20, 260, 300, 25,
				                                 _("Contrast, text and cursor size..."));
				looks->callback(appearance_cb);
			seeing->end();

			Fl_Group *keyboard = tab(_("Keyboard"));
				sticky = check(45, _("Sticky keys: press Shift, Ctrl, Alt or Super one at a time"),
				               setting("keyboard.sticky_keys", "0"));
				int slow_now = atoi(setting("keyboard.slow_keys_ms", "0").c_str());
				slow = check(75, _("Slow keys: a key must be held down"), slow_now > 0 ? "1" : "0");
				slow_ms = slider(120, _("Time to hold (ms)"), 100, 2000, 50,
				                 slow_now > 0 ? slow_now : 300);
				int bounce_now = atoi(setting("keyboard.bounce_keys_ms", "0").c_str());
				bounce = check(150, _("Bounce keys: ignore quick repeated presses"),
				               bounce_now > 0 ? "1" : "0");
				bounce_ms = slider(195, _("Time between presses (ms)"), 100, 2000, 50,
				                   bounce_now > 0 ? bounce_now : 300);
				toggles = check(230, _("Tell when Caps Lock or Num Lock changes"),
				                setting("keyboard.toggle_notice", "0"));
				focus_frame = check(260, _("Frame around the control that has the keyboard"),
				                    Fl::option(Fl::OPTION_VISIBLE_FOCUS) ? "1" : "0");
			keyboard->end();

			Fl_Group *pointer = tab(_("Pointer"));
				mouse_keys = check(45, _("Move the pointer with the number pad"),
				                   setting("keyboard.mouse_keys", "0"));
				mouse_speed = slider(100, _("Top speed (pixels per second)"), 100, 3000, 100,
				                     atoi(setting("keyboard.mouse_keys_speed", "800").c_str()));
				note(140, 110, _("With Num Lock off: the arrows and corners move; 5 clicks, + double "
				                 "clicks, 0 holds the button and . lets it go; / * and - choose "
				                 "the left, middle or right button."));
			pointer->end();

			if(!compositor) {
				for(Fl_Widget *w : {(Fl_Widget *)sticky, (Fl_Widget *)slow, (Fl_Widget *)slow_ms,
				                    (Fl_Widget *)bounce, (Fl_Widget *)bounce_ms, (Fl_Widget *)toggles,
				                    (Fl_Widget *)mouse_keys, (Fl_Widget *)mouse_speed})
					w->deactivate();
				win->label(_("Accessibility (keys and magnifier need the EDE compositor)"));
			}
		tabs->end();

		Fl_Button *ok = new Fl_Button(160, 305, 85, 25, _("&OK"));
		ok->callback(ok_cb);
		Fl_Button *cancel = new Fl_Button(255, 305, 85, 25, _("&Cancel"));
		cancel->callback(cancel_cb);
		Fl_Button *apply = new Fl_Button(350, 305, 85, 25, _("&Apply"));
		apply->callback(apply_cb);
	win->end();
	win->callback(cancel_cb);

	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
