// SPDX-FileCopyrightText: 2007-2009 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * ede-autostart
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2007-2009 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
#include <edelib/Nls.h>
#include <ctype.h>
#include <filesystem>
#include <string_view>
#include <unistd.h>
#include <config.h>
#endif

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <limits.h>
#include <errno.h>

#include <FL/Fl.H>
#include <FL/Fl_Check_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>

#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <edelib/StrUtil.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <set>
#include <vector>
#include <edelib/Util.h>
#include <edelib/DesktopFile.h>
#include <edelib/Debug.h>
#include <edelib/Run.h>
#include <edelib/MessageBox.h>
#include <edelib/Window.h>
#include <edelib/IconLoader.h>
#include <edelib/WindowUtils.h>
#include <edelib/Ede.h>

EDELIB_NS_USING_AS(Window, AppWindow)
using std::string;
EDELIB_NS_USING_LIST(9, (DesktopFile,
						  IconLoader,
						  system_config_dirs,
						  user_config_dir,
						  run_async,
						  ask,
						  alert,
						  window_center_on_screen,
						  ICON_SIZE_MEDIUM))

#define CHECK_ARGV(argv, pshort, plong) ((strcmp(argv, pshort) == 0) || (strcmp(argv, plong) == 0))

#ifdef DEBUG_AUTOSTART_RUN
 #define AUTOSTART_RUN(s) E_DEBUG("Executing %s\n", s)
#else
 #define AUTOSTART_RUN(s) run_async(s)
#endif

#define AUTOSTART_DIRNAME "/autostart/"

/* ordered names that will be searched */
static const char* autostart_names[] = {
	".autorun",
	"autorun",
	"autorun.sh",
	0
};

struct DialogEntry {
	std::string name;
	std::string exec;
	std::string comment;
};

typedef std::list<std::string>   StringList; /* what edelib's system_config_dirs() fills */
typedef std::vector<DialogEntry> DialogEntryList;

static AppWindow*        dialog_win;
static Fl_Check_Browser* cbrowser;

/*
 * Drops every file whose name (ignoring the directory) was already seen: the first one has
 * priority, as the specification requires. So a user file with 'Hidden = true' also hides the
 * system file of the same name.
 */
static void unique_by_basename(StringList &lst) {
	std::set<std::string> seen;
	lst.remove_if([&seen](const std::string &path) {
		return !seen.insert(path.substr(path.rfind('/') + 1)).second;
	});
}

static void entry_list_run_clear(DialogEntryList &l, bool run) {
	if(run) {
		for(const DialogEntry &e : l)
			AUTOSTART_RUN(e.exec.c_str());
	}

	l.clear();
}

static void dialog_runsel_cb(Fl_Widget*, void* e) {
	DialogEntryList* lst = (DialogEntryList*)e;
	E_ASSERT(lst->size() == (unsigned int)cbrowser->nitems() && "Size mismatch in local list and browser widget");

	for(int i = 1; i <= cbrowser->nitems(); i++) {
		if(cbrowser->checked(i))
			AUTOSTART_RUN((*lst)[i - 1].exec.c_str());
	}

	dialog_win->hide();
	entry_list_run_clear(*lst, false);
}

static void dialog_runall_cb(Fl_Widget*, void* e) {
	DialogEntryList* lst = (DialogEntryList*)e;
	E_ASSERT(lst->size() == (unsigned int)cbrowser->nitems() && "Size mismatch in local list and browser widget");

	dialog_win->hide();
	entry_list_run_clear(*lst, true);
}

static void dialog_close_cb(Fl_Widget*, void* e) {
	dialog_win->hide();

	DialogEntryList* lst = (DialogEntryList*)e;
	entry_list_run_clear(*lst, false);
}

static void run_autostart_dialog(DialogEntryList& l) {
	DialogEntryList* ptr = (DialogEntryList*)&l;

	dialog_win = new AppWindow(370, 305, _("Autostart warning"));
	dialog_win->begin();
		Fl_Box* img = new Fl_Box(10, 10, 65, 60);
		Fl_Image* ii = (Fl_Image*)IconLoader::get("dialog-warning", ICON_SIZE_MEDIUM);
		img->image(ii);

		Fl_Box* txt = new Fl_Box(80, 10, 280, 60, _("The following applications are "
													"registered for starting. Please choose what to do next"));
		txt->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
		cbrowser = new Fl_Check_Browser(10, 75, 350, 185);

		for(const DialogEntry &e : l) {
			if(e.comment.empty())
				cbrowser->add(e.name.c_str());
			else
				cbrowser->add((e.name + " (" + e.comment + ")").c_str());
		}

		Fl_Button* rsel = new Fl_Button(45, 270, 125, 25, _("Run &selected"));
		rsel->callback(dialog_runsel_cb, ptr);

		Fl_Button* rall = new Fl_Button(175, 270, 90, 25, _("&Run all"));
		rall->callback(dialog_runall_cb, ptr);

		Fl_Button* cancel  = new Fl_Button(270, 270, 90, 25, _("&Cancel"));
		cancel->callback(dialog_close_cb, ptr);
		cancel->take_focus();
	dialog_win->end();
	window_center_on_screen(dialog_win);
	dialog_win->show();

	while(dialog_win->shown())
		Fl::wait();
}

/* visible entries of a directory with their full path, sorted by name; empty if it cannot be read */
static void list_dir(const std::string &dir, StringList &lst) {
	lst.clear();

	std::error_code ec;
	std::filesystem::directory_iterator it(dir, ec);
	if(ec)
		return;

	for(const std::filesystem::directory_entry &e : it) {
		std::string name = e.path().filename().string();
		if(name[0] != '.')
			lst.push_back(dir + (dir.back() == '/' ? "" : "/") + name);
	}

	lst.sort();
}

static void lower(char *s) {
	for(; *s; s++)
		*s = (char)tolower((unsigned char)*s);
}


static void perform_autostart(bool safe) {
	std::string adir = edelib::user_config_dir();
	adir += AUTOSTART_DIRNAME;

	StringList dfiles, sysdirs, tmp;

	list_dir(adir, dfiles);

	system_config_dirs(sysdirs);
	for(const std::string &sysdir : sysdirs) {
		list_dir(sysdir + AUTOSTART_DIRNAME, tmp);
		dfiles.splice(dfiles.end(), tmp);
	}

	if(dfiles.empty()) return;

	/*
	 * Remove duplicates where first one seen have priority to be keept. This way is required by spec. 
	 *
	 * Also handle this case (noted in spec): * if $XDG_CONFIG_HOME/autostart/foo.desktop and $XDG_CONFIG_DIRS/autostart/foo.desktop
	 * exists, but $XDG_CONFIG_HOME/autostart/foo.desktop have 'Hidden = true', * $XDG_CONFIG_DIRS/autostart/foo.autostart is ignored too.
	 *
	 * Later is implied via unique_by_basename().
	 */
	unique_by_basename(dfiles);

	const char* name;
	char buf[1024];
	DesktopFile df;
	DialogEntryList entry_list;

	for(const std::string &file : dfiles) {
		name = file.c_str();

		if(!std::string_view(name).ends_with(".desktop"))
			continue;

		if(!df.load(name)) {
			E_WARNING(_("%s: Can't load '%s'. Skipping...\n"), E_STRLOC, name);
			continue;
		}

		/* obey to OnlyShowIn rule */
		if(df.only_show_in(buf, sizeof(buf))) {
			lower(buf);
			if(strstr(buf, "ede") == NULL)
				continue;
		}

		/* obey to NotShowIn rule */
		if(df.not_show_in(buf, sizeof(buf))) {
			lower(buf);
			if(strstr(buf, "ede") != NULL)
				continue;
		}
		
 		/* files marked as hidden must be skipped */
		if(df.hidden() || !df.exec(buf, sizeof(buf)))
			continue;

		DialogEntry en;
		en.exec = buf;

		/* figure out the name */
		if(df.name(buf, sizeof(buf)))
			en.name = buf;
		else
			en.name = name;

		/* get the comment */
		if(df.comment(buf, sizeof(buf)))
			en.comment = buf;

		entry_list.push_back(std::move(en));
	}

	if(entry_list.empty())
		return;

	if(safe)
		run_autostart_dialog(entry_list);
	else
		entry_list_run_clear(entry_list, true);
}

static void perform_autostart_scripts(const char* dir) {
	std::error_code ec;

	for(int i = 0; autostart_names[i]; i++) {
		const std::string path = std::string(dir) + "/" + autostart_names[i];

		if(std::filesystem::is_regular_file(path, ec) && access(path.c_str(), X_OK) == 0) {
			if(ask(_("Mounted media at '%s' would like to start some files. "
					 "Content of these files is not checked and could be malicious. "
					 "Would you like to start them?"), dir))
			{
				/* spec said how we must chdir to the root of the medium */
				errno = 0;
				if(chdir(dir) == 0)
					AUTOSTART_RUN(path.c_str());
				else
					alert(_("Unable to change folder: %s"), strerror(errno));
			}

			/* we only match the one file */
			break;
		}
	}
}

static void help(void) {
	puts(_("Usage: ede-autostart [OPTIONS]"));
	puts(_("EDE autostart utility"));
	puts(_("Options:"));
	puts(_("  -h, --help         this help"));
	puts(_("  -s, --safe         show dialog of commands to be executed"));
	puts(_("  -m, --media [DEST] execute autostart scripts from mounted [DEST]"));
}

static const char* next_param(int curr, char** argv, int argc) {
	int j = curr + 1;
	if(j >= argc)
		return NULL;
	if(argv[j][0] == '-')
		return NULL;
	return argv[j];
}

int main(int argc, char** argv) {
	EDE_APPLICATION("ede-autostart");

	if(argc == 1) {
		perform_autostart(false);
		return 0;
	}

	const char *a, *media = NULL;
	bool safe = false;

	for(int i = 1; i < argc; i++) {
		a = argv[i];
		if(CHECK_ARGV(a, "-h", "--help")) {
			help();
			return 0;
		}

		if(CHECK_ARGV(a, "-s", "--safe")) {
			safe = true;
		} else if(CHECK_ARGV(a, "-m", "--media")) {
			media = next_param(i, argv, argc);
			if(!media) {
				puts(_("Missing media parameter"));
				return 1;
			}

			i++;
		} else {
			printf(_("Unknown '%s' parameter. Run 'ede-autostart -h' for options\n"), a);
			return 1;
		}
	}

	if(media == NULL)
		perform_autostart(safe);
	else
		perform_autostart_scripts(media);
	return 0;
}
