// SPDX-FileCopyrightText: 2012-2014 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012-2014 Sanel Zukan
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

#ifdef HAVE_CONFIG_H
#include <edelib/Nls.h>
#include <string_view>
#include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <ctype.h>
#include <limits.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Pixmap.H>

#include <edelib/Run.h>
#include <edelib/Db.h>
#include <edelib/Window.h>
#include <edelib/Debug.h>
#include <edelib/MessageBox.h>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <vector>
#include <edelib/WindowUtils.h>
#include <edelib/DesktopFile.h>
#include <edelib/StrUtil.h>
#include <edelib/Debug.h>
#include <algorithm>
#include <regex>
#include <edelib/Util.h>
#include <edelib/Ede.h>
#include <edelib/MimeApps.h>
#include <edelib/MimeType.h>

#include "icons/run.xpm"

/* so value could be directed returned to shell */
#define RETURN_FROM_BOOL(v) (v != false)

/* config name where all things are stored and read from */

/* patterns for guessing user input */
#define REGEX_PATTERN_MAIL "\\b[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\\.[a-zA-Z]{2,4}\\b"
#define REGEX_PATTERN_URL  "((http|https|ftp|gopher|!file):\\/\\/|www)[a-zA-Z0-9\\-\\._]+\\/?[a-zA-Z0-9_\\.\\-\\?\\+\\/~=&#;,]*[a-zA-Z0-9\\/]{1}"

/* list of known terminals */
static const char *known_terminals[] = {
	/* ours, then foot: a native Wayland terminal for the labwc session */
	"ede-terminal",
	"foot",
	"xterm",
	"rxvt",
	"urxvt",
	"mrxvt",
	"st",
	"Terminal",
	"gnome-terminal",
	"konsole",
	0
};

/*
 * Graphical web browsers tried when the preferred one is not installed. Only native
 * Wayland clients: there is no XWayland, so X11-only browsers (dillo) would not start.
 */
static const char *known_browsers[] = {
	"ede-web",
	"firefox",
	"firefox-esr",
	"chromium",
	"google-chrome",
	"epiphany-browser",
	"epiphany",
	"falkon",
	"konqueror",
	"qutebrowser",
	"midori",
	0
};

/*
 * File managers tried for a folder when the preferred one is not installed: EDE's own
 * first, then native Wayland ones.
 */
static const char *known_file_managers[] = {
	"ede-files",
	"thunar",
	"pcmanfm-qt",
	"nautilus",
	"dolphin",
	"caja",
	"nemo",
	0
};

/*
 * Commands that hand a URL back to $BROWSER, which the EDE session points at ede-browser
 * (this program): using one of them as the browser would start ede-launch again forever.
 */
static const char *browser_delegates[] = {
	"xdg-open",
	"sensible-browser",
	"ede-browser",
	0
};

EDELIB_NS_USING_AS(Window, LaunchWindow)
using std::string;
EDELIB_NS_USING_LIST(9, (DesktopFile,
						  DESK_FILE_TYPE_APPLICATION,
						  run_sync,
						  run_async,
						  alert,
						  message,
						  file_path,
						  window_center_on_screen,
						  system_data_dirs))

static Fl_Pixmap        image_run((const char**)run_xpm);
static Fl_Input*        dialog_input;
static Fl_Check_Button *in_term;

static void help(void) {
	puts(_("Usage: ede-launch [OPTIONS] [PROGRAM]"));
	puts(_("EDE program launcher"));
	puts(_("Options:"));
	puts(_("   -h, --help                            show this help"));
	puts(_("   -l, --launch [TYPE] [PARAMETERS]      launch preferred application of TYPE with"));
	puts(_("                                         given PARAMETERS; see Types below"));
	puts(_("   -w, --working-dir [DIR]               run programs with DIR as working directory\n"));
	puts(_("Types:"));
	puts(_("   browser                               preferred web browser"));
	puts(_("   mail                                  preferred mail reader")); 
	puts(_("   terminal                              preferred terminal"));
	puts(_("   file_manager                          preferred file manager\n"));
	puts(_("Example:"));
	puts(_("   ede-launch --launch browser http://www.foo.com"));
	puts(_("   ede-launch --launch mail mailto:foo@foo.com"));
	puts(_("   ede-launch foo@foo.com"));
	puts(_("   ede-launch gvim"));
	puts(_("   ede-launch ~/Desktop/foo.desktop"));
}

/* 1 when the pattern is found in str, 0 when it is not, -1 for an invalid pattern */
static int re_match(const char *p, const char *str) {
	try {
		return std::regex_search(str, std::regex(p)) ? 1 : 0;
	} catch(const std::regex_error &) {
		return -1;
	}
}

/* the value of a key of the database, or NULL; valid until the next call */
static const char *setting_get(const std::string &key) {
	static std::string value;
	edelib::Db db;
	if(!db.open_default()) return NULL;

	value = db.get(key, "");
	return value.empty() ? NULL : value.c_str();
}

static char *get_basename(const char* path) {
	char *p = (char*)strrchr(path, '/');
	return p ? p + 1 : p;
}

/* the words of a command line, split at spaces */
static std::vector<std::string> cmd_split(std::string_view cmd) {
	std::vector<std::string> words;

	for(std::size_t start = 0; (start = cmd.find_first_not_of(' ', start)) != std::string_view::npos; ) {
		std::size_t end = cmd.find(' ', start);
		if(end == std::string_view::npos) end = cmd.size();
		words.emplace_back(cmd.substr(start, end - start));
		start = end;
	}

	return words;
}

static bool allowed_launch_type(const char *t) {
	E_RETURN_VAL_IF_FAIL(t != 0, false);

	/* should be synced with keys from ede-preferred-applications */
	static const char *launch_types[] = {
		"browser",
		"mail",
		"terminal",
		"file_manager",
		0
	};

	for(int i = 0; launch_types[i]; i++) {
		/* we do not allow >= 64 chars from user input */
		if(strncmp(t, launch_types[i], 64) == 0)
			return true;
	}

	return false;
}

/* 't' names an installed terminal program (the console and "dumb" are not programs) */
static bool valid_term(const char *t, std::string &ret) {
	if(!t || strcmp(t, "linux") == 0 || strcmp(t, "dumb") == 0)
		return false;

	ret = file_path(t, false);
	return !ret.empty();
}

static bool find_terminal(std::string &ret) {
	const char *term = setting_get("preferred.terminal");
	if(term) {
		ret = term;
		return true;
	}

	if(valid_term(getenv("EDE_LAUNCH_TERMINAL"), ret))
		return true;

	for(int i = 0; known_terminals[i]; i++) {
		if(valid_term(known_terminals[i], ret))
			return true;
	}

	return false;
}

/* true if the first word of 'cmd' is an executable in $PATH (or an executable path) */
static bool program_installed(const char *cmd) {
	std::string_view v(cmd);
	v = v.substr(0, v.find(' '));
	if(v.empty()) return false;

	std::string prog(v);
	if(prog.find('/') != std::string::npos)
		return access(prog.c_str(), X_OK) == 0;

	return !file_path(prog.c_str(), false).empty();
}

static bool browser_delegates_back(const char *cmd) {
	std::string_view v(cmd);
	v = v.substr(0, v.find(' '));
	if(auto slash = v.rfind('/'); slash != std::string_view::npos)
		v = v.substr(slash + 1);

	for(int i = 0; browser_delegates[i]; i++) {
		if(v == browser_delegates[i])
			return true;
	}

	return false;
}

/*
 * The preferred browser if it is installed, otherwise the first known one that is.
 * The default preference (ede-web) is only built where WPE WebKit is installed.
 */
static bool find_browser(std::string &ret) {
	const char *pref = setting_get("preferred.browser");
	if(pref && !browser_delegates_back(pref) && program_installed(pref)) {
		ret = pref;
		return true;
	}

	for(int i = 0; known_browsers[i]; i++) {
		if(program_installed(known_browsers[i])) {
			ret = known_browsers[i];
			return true;
		}
	}

	return false;
}

/* without a browser, say so: before, the request failed with nothing on the screen */
static void no_browser_message(void) {
	message(_("No web browser is installed.\n\n"
			  "Install one (for example Firefox) to open web pages and help documents.\n"
			  "If you have more than one, choose it in Preferred Applications."));
}

static void start_crasher(const char* cmd, int sig, int pid) {
	const char *ede_app_flag = "", *base = get_basename(cmd);

	/* this means the app was called without full path */
	if(!base) base = cmd;

	/* 
	 * determine is our app by checking the prefix; we don't want user to send bug reports about crashes 
	 * of foreign applications
	 */
	if((strncmp(base, "ede-", 4) == 0) || (strncmp(base, "edelib-", 7) == 0))
		ede_app_flag = "--edeapp";

	/* call edelib implementation instead start_child_process() to prevents loops if 'ede-crasher' crashes */
	run_sync(PREFIX "/bin/ede-crasher %s --appname %s --apppath %s --signal %i --pid %i", ede_app_flag, base, cmd, sig, pid);
}

/* 'argv', when given, is run as it is (words with spaces stay whole); 'cmd' is then only for messages */
static int start_child_process(const char* cmd, const std::vector<std::string> *argv = NULL) {
	int pid;
	std::vector<std::string> words = argv ? *argv : cmd_split(cmd);

	/* an empty command has nothing to execute (execvp(NULL) would crash the child) */
	if(words.empty())
		return 199;

	/* what execvp() takes, pointing into 'words' */
	std::vector<char*> params;
	params.reserve(words.size() + 1);
	for(std::string &w : words)
		params.push_back(w.data());
	params.push_back(NULL);

	signal(SIGCHLD, SIG_DFL);

	/*
	 * The child inherits our stdin, stdout and stderr. It used to get pipes that nobody read
	 * while we wait for it below, so a program that wrote more than a pipe buffer blocked forever.
	 */
	pid = fork();
	switch(pid) {
		case 0:
			/* child process */
			errno = 0;

			/* start it */
			execvp(params[0], params.data());

			/* some programs use value 2 (tar) */
			if(errno == 2)
				_exit(199);
			else
				_exit(errno);
			break;
		case -1:
			E_WARNING(_("%s: fork() failed with '%s'\n"), E_STRLOC, strerror(errno));
			/* there is no child to wait for */
			return 1;
		default:
			/* parent */
			break;
	}

	int status = 0, ret = 1;
	errno = 0;
	if(waitpid(pid, &status, 0) < 0) {
		E_WARNING(_("%s: waitpid() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return 1;
	}

	if(WIFEXITED(status)) {
		ret = WEXITSTATUS(status);
	} else if(WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV) {
		start_crasher(cmd, SIGSEGV, pid);
	} else {
		E_WARNING(_("%s: child '%s' killed\n"), E_STRLOC, cmd);
	}

	return ret;
}

static int start_child_process_with_core(const char* cmd, const std::vector<std::string> *argv = NULL) {
#ifndef __minix
	/* 
	 * Minix does not have setrlimit() so we disable everything as by default it
	 * will dump core.
	 */
	struct rlimit r;
	errno = 0;

	if(getrlimit(RLIMIT_CORE, &r) == -1) {
		E_WARNING(_("%s: gerlimit() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return -1;
	}

	rlim_t old = r.rlim_cur;
	r.rlim_cur = RLIM_INFINITY;

	if(setrlimit(RLIMIT_CORE, &r) == -1) {
		E_WARNING(_("%s: setrlimit() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return -1;
	}
#endif
	int ret = start_child_process(cmd, argv);

#ifndef __minix
	r.rlim_cur = old;
	if(setrlimit(RLIMIT_CORE, &r) == -1) {
		E_WARNING(_("%s: setrlimit() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return -1;
	}
#endif

	return ret;
}

static bool start_child(const char *cmd, const std::vector<std::string> *argv = NULL) {
	E_DEBUG(E_STRLOC ": Starting '%s'\n", cmd);
	int ret = start_child_process_with_core(cmd, argv);

	if(ret == 199) {
		alert(_("Program '%s' not found.\n\nPlease check if given path to the "
				"executable was correct or adjust $PATH environment variable to "
				"point to the directory where target executable exists"), cmd);

		return false;
	}

	if(ret == EACCES) {
		/* now check the if file is executable since EACCES is common error if not so */
		if(access(cmd, X_OK) != 0)
			alert(_("You are trying to execute '%s', but it is not executable file"), cmd);
		else
			alert(_("You do not have enough permissions to execute '%s'"), cmd);

		return false;
	}

	return true;
}

static bool start_child_in_term(const char *cmd) {
	std::string term;

	if(!find_terminal(term)) {
		E_WARNING(_("%s: unable to find any suitable terminal\n"), E_STRLOC);
		return false;
	}

	/* construct TERM -e cmd */
	term += " -e ";
	term += cmd;
	return start_child(term.c_str());
}

static bool start_desktop_file(const char *cmd) {
	DesktopFile d;

	if(!d.load(cmd)) {
		alert(_("Unable to load .desktop file '%s'. Got: %s"), cmd, d.strerror());
		return false;
	}

	if(d.type() != DESK_FILE_TYPE_APPLICATION) {
		alert(_("Starting other types of .desktop files except 'Application' is not supported now"));
		return false;
	}

	char buf[PATH_MAX];

	/*
	 * Determine working directory and set it first, to reuse buffer. Note that
	 * it will override working directory path set from command line.
	 */
	if(d.path(buf, PATH_MAX)) {
		errno = 0;
		if(chdir(buf) < 0) {
			alert(_("Unable to change directory to '%s'. Got '%s' (%i)"), buf, strerror(errno), errno);
		}
	}

	if(!d.exec(buf, PATH_MAX)) {
		alert(_("Unable to run '%s'.\nProbably the file is malformed or 'Exec' key has program which is not installed"), cmd);
		return false;
	}

	/* no files are given: drop the field codes (%f, %U...), "%%" is a percent sign */
	std::string line;
	for(const char *p = buf; *p; p++) {
		if(*p != '%') line += *p;
		else if(p[1]) {
			if(*++p == '%') line += '%';
		}
	}
	strncpy(buf, line.c_str(), sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = '\0';

	if(d.terminal())
		return start_child_in_term(buf);

	return start_child(buf);
}

/* concat all arguments preparing it for start_child() */
/* the preferred file manager if it is installed, otherwise the first known one that is */
static bool find_file_manager(std::string &ret) {
	const char *pref = setting_get("preferred.file_manager");
	if(pref && program_installed(pref)) {
		ret = pref;
		return true;
	}

	for(int i = 0; known_file_managers[i]; i++) {
		if(program_installed(known_file_managers[i])) {
			ret = known_file_managers[i];
			return true;
		}
	}

	return false;
}

static bool is_directory(const char *path) {
	struct stat st;
	return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/*
 * Opens the folders argv[start..argc) with the file manager (none: the file manager alone).
 * Before, a folder was run as a program ("not an executable file"), so a folder on the
 * desktop could not be opened at all.
 */
static bool open_folders(int start, int argc, char **argv) {
	std::string fm;
	if(!find_file_manager(fm)) {
		message(_("No file manager is installed.\n\n"
				  "Install one (EDE's is ede-files) to open folders.\n"
				  "If you have more than one, choose it in Preferred Applications."));
		return false;
	}

	/* the preference may carry options ("thunar --daemon"); the folders are added whole */
	std::vector<std::string> args = cmd_split(fm);
	args.insert(args.end(), argv + start, argv + argc);

	std::string cmd = fm;
	for(int i = start; i < argc; i++) {
		cmd += ' ';
		cmd += argv[i];
	}

	return start_child(cmd.c_str(), &args);
}

/* a path to a file that is not a program: what the desktop icons and the file manager open */
static bool is_document(const char *path) {
	struct stat st;
	if(!strchr(path, '/') || stat(path, &st) != 0 || !S_ISREG(st.st_mode))
		return false;
	if(access(path, X_OK) != 0)
		return true;

	/* FAT and NTFS volumes mark every file as executable */
	edelib::MimeType mime;
	if(!mime.set(path))
		return false;
	return !mime.subclass_of("application/x-executable") && !mime.subclass_of("application/x-sharedlib") &&
		   !mime.subclass_of("application/x-shellscript") && mime.type() != "application/x-pie-executable";
}

/* opens a document with the default program of its type (ede-mimeapps.list, mimeapps.list) */
static bool open_document(const char *path) {
	std::vector<std::string> types;
	edelib::MimeType mime;
	if(mime.set(path)) {
		types.push_back(mime.type());
		if(mime.subclass_of("text/plain"))
			types.push_back("text/plain");
	}

	edelib::mimeapps::App app = edelib::mimeapps::find(types, path);
	if(app.argv.empty()) {
		message(_("No program is installed to open this kind of file:\n%s"), path);
		return false;
	}

	if(app.terminal) {
		std::string term;
		if(!find_terminal(term)) {
			message(_("No program is installed to open this kind of file:\n%s"), path);
			return false;
		}
		std::vector<std::string> args = cmd_split(term);
		args.push_back("-e");
		app.argv.insert(app.argv.begin(), args.begin(), args.end());
	}

	return start_child(app.argv[0].c_str(), &app.argv);
}

static void join_args(int start, int argc, char **argv, const char *program, std::string &ret, bool is_mailto = false) {
	std::string args;

	/* append program if given */
	if(program) {
		args = program;
		args += ' ';
	}

	/* 'mailto' is handled special */
	if(is_mailto) args += "mailto:";

	for(int i = start; i < argc; i++) {
		args += argv[i];
		args += ' ';
	}

	/* remove start/ending quotes and spaces */
	auto trimmed = [](char c) { return c == '"' || isspace(static_cast<unsigned char>(c)); };
	while(!args.empty() && trimmed(args.back()))
		args.pop_back();
	ret.assign(std::find_if_not(args.begin(), args.end(), trimmed), args.end());
}

static void cancel_cb(Fl_Widget*, void* w) {
	LaunchWindow* win = (LaunchWindow*)w;
	win->hide();
}

static void ok_cb(Fl_Widget*, void* w) {
	LaunchWindow* win = (LaunchWindow*)w;
	const char* cmd = dialog_input->value();
	bool started = false;

	win->hide();

	/* do not block dialog when program is starting */
	Fl::check();

	/* TODO: is 'cmd' safe after hide? */
	started = (in_term->value()) ? start_child_in_term(cmd) : start_child(cmd);

	if(!started) {
		/* show dialog again */
		win->show();

		if(cmd) 
			dialog_input->insert_position(0, dialog_input->size());
	} else {
		edelib::Db db;
		if(db.open_default(true))
			db.set("launcher.last_command", cmd);
	}
}

static int start_dialog(int argc, char** argv) {
	LaunchWindow* win = new LaunchWindow(370, 195, _("Run Command"));
	win->begin();
		Fl_Box* icon = new Fl_Box(10, 10, 55, 55);
		icon->image(image_run);

		Fl_Box* txt = new Fl_Box(70, 10, 290, 69, _("Enter the name of the application you would like to run"));
		txt->align(132|FL_ALIGN_INSIDE);

		dialog_input = new Fl_Input(70, 90, 290, 25, _("Open:"));

		const char *cmd = setting_get("launcher.last_command");
		if(cmd) {
			dialog_input->value(cmd);
			/* make text appear selected */
			dialog_input->insert_position(0, dialog_input->size());
		}

		in_term = new Fl_Check_Button(70, 125, 290, 25, _("Run in terminal"));
		in_term->down_box(FL_DOWN_BOX);

		Fl_Button* ok = new Fl_Button(175, 160, 90, 25, _("&OK"));
		ok->callback(ok_cb, win);
		Fl_Button* cancel = new Fl_Button(270, 160, 90, 25, _("&Cancel"));
		cancel->callback(cancel_cb, win);
	win->end();

	window_center_on_screen(win);
	win->show(argc, argv);

	return Fl::run();
}

#define CHECK_ARGV(argv, pshort, plong) ((strcmp(argv, pshort) == 0) || (strcmp(argv, plong) == 0))

static const char* next_param(int curr, char **argv, int argc) {
	int j = curr + 1;
	if(j >= argc)
		return NULL;
	if(argv[j][0] == '-')
		return NULL;
	return argv[j];
}

int main(int argc, char** argv) {
	EDE_APPLICATION("ede-launch");

	int        ca = 1; /* current argument index */
	const char *cwd, *launch_type;
	cwd = launch_type = 0;

	/* in case if ede-launch launches itself; just skip ourself and use the rest of arguments */
	while(argv[ca] && strstr(argv[ca], "ede-launch") != NULL)
		ca++;

	/* start dialog if we have nothing */
	if(!argv[ca])
		return start_dialog(argc, argv);

	/* parse args and stop as soon as detected first non-parameter value (not counting parameter values) */
	for(; ca < argc; ca++) {
		if(argv[ca][0] != '-') break;

		if(CHECK_ARGV(argv[ca], "-h", "--help")) {
			help();
			return 0;
		}
		
		if(CHECK_ARGV(argv[ca], "-l", "--launch")) {
			launch_type = next_param(ca, argv, argc);
			if(!launch_type) {
				puts(_("Missing lauch type. Run program with '-h' to see options"));
				return 1;
			}

			if(!allowed_launch_type(launch_type)) {
				puts(_("This is not allowed launch type. Run program with '-h' to see options"));
				return 1;
			}

			ca++;
			continue;
		} 

		if(CHECK_ARGV(argv[ca], "-w", "--working-dir")) {
			cwd = next_param(ca, argv, argc);
			if(!cwd) {
				puts(_("Missing working directory parameter. Run program with '-h' to see options"));
				return 1;
			}

			ca++;
			continue;
		}

		printf(_("Bad parameter '%s'. Run program with '-h' to see options\n"), argv[ca]);
		return 1;
	}

	/* make sure we have something to run but only if --launch isn't used */
	if(!argv[ca] && !launch_type) {
		puts(_("Missing execution parameter(s). Run program with '-h' to see options"));
		return 1;
	}

	/* setup working dir */
	if(cwd) {
		errno = 0;
		if(chdir(cwd) != 0) {
			alert(_("Unable to change directory to '%s'. Got '%s' (%i)"), cwd, strerror(errno), errno);
			return 1;
		}
	}
	
	/* a folder (from the desktop, for example) opens in the file manager */
	if((!launch_type || strcmp(launch_type, "file_manager") == 0) && argv[ca] && is_directory(argv[ca]))
		return RETURN_FROM_BOOL(open_folders(ca, argc, argv));

	/* check if we have .desktop file */
	if(argv[ca] && std::string_view(argv[ca]).ends_with(".desktop"))
		return RETURN_FROM_BOOL(start_desktop_file(argv[ca]));

	if(!launch_type && argv[ca] && is_document(argv[ca]))
		return RETURN_FROM_BOOL(open_document(argv[ca]));

	/* make arguments and exec program */
	std::string     args;
	std::string     browser;
	const char *prog = NULL;

	if(launch_type && strcmp(launch_type, "browser") == 0) {
		if(!find_browser(browser)) {
			no_browser_message();
			return 1;
		}

		join_args(ca, argc, argv, browser.c_str(), args);
	} else if(launch_type && strcmp(launch_type, "file_manager") == 0) {
		/* with no folder: the file manager alone, at its default place */
		return RETURN_FROM_BOOL(open_folders(ca, argc, argv));
	} else if(launch_type) {
		/* explicitly launch what user requested */
		prog = setting_get(std::string("preferred.") + launch_type);

		if(!prog) {
			E_WARNING(_("%s: Unable to find out launch type\n"), E_STRLOC);
			return 1;
		}

		join_args(ca, argc, argv, prog, args);
	} else {
		bool mailto = false;

		/* 
		 * guess what arg we got; if got something like web url or mail address, launch preferred apps with it
		 * Note however how this matching works on only one argument; other would be ignored
		 */
		if(re_match(REGEX_PATTERN_MAIL, argv[ca]) > 0) {
			prog = setting_get("preferred.mail");
			if(!prog) {
				E_WARNING(_("%s: Unable to find mail agent\n"), E_STRLOC);
				return 1;
			}

			mailto = true;

			/* use only one argumet */
			argc = ca + 1;
		} else if(re_match(REGEX_PATTERN_URL, argv[ca]) > 0) {
			if(!find_browser(browser)) {
				no_browser_message();
				return 1;
			}

			prog = browser.c_str();

			/* use only one argumet */
			argc = ca + 1;
		}

		/* if 'prog' was left to be NULL, argc[ca] will be seen as program to be run */
		join_args(ca, argc, argv, prog, args, mailto);
	}

	return RETURN_FROM_BOOL(start_child(args.c_str()));
}
