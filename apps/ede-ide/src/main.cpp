// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-ide: code editor for EDE, inspired by Glimmer.

#include <unistd.h>
#include <clocale>
#include "Tr.h"
#include "App.h"
#include "EditorWindow.h"
#include "Paths.h"
#include "ede-ide-config.h"

#include <FL/Fl.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Window.H>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef EDE_ROUNDED
#include <edelib/Rounded.h>
#endif

namespace {

void print_version() {
    // Exactly "<name> x.y.z": EDE's CI checks this line.
    std::printf(_("ede-ide %s\n"), EDE_IDE_VERSION);
}

void print_help() {
    std::printf(_("Usage: ede-ide [OPTION...] [FILE[:LINE[:COLUMN]] | +LINE FILE]...\n"
                "Code editor for EDE, inspired by Glimmer.\n\n"
                "  -f, --file=FILE     open a file\n"
                "  -l, --line=LINE     go to a line in the file given with -f\n"
                "  -n, --none          do not reopen the files of the last session nor open\n"
                "                      the files given without -f (also --new-session)\n"
                "  -s, --session=FILE  open a saved session\n"
                "  -v, --version       show the version and exit\n"
                "  -h, -?, --help      show this help and exit\n\n"
                "FLTK options such as -geometry or -scheme are accepted too.\n"));
}

struct FileArg {
    std::string path;
    int line = 0;
    int column = 0;
};

// "file:12" or "file:12:5" (as compilers print them), if the plain name
// does not exist.
FileArg parse_file_arg(const std::string &arg) {
    FileArg f;
    f.path = arg;
    if (::access(arg.c_str(), R_OK) == 0)
        return f;
    size_t c1 = arg.rfind(':');
    if (c1 == std::string::npos || c1 == 0)
        return f;
    auto all_digits = [](const std::string &s) {
        return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
    };
    std::string tail = arg.substr(c1 + 1);
    if (!all_digits(tail))
        return f;
    size_t c2 = arg.rfind(':', c1 - 1);
    if (c2 != std::string::npos && c2 > 0 && all_digits(arg.substr(c2 + 1, c1 - c2 - 1))) {
        f.path = arg.substr(0, c2);
        f.line = std::atoi(arg.substr(c2 + 1, c1 - c2 - 1).c_str());
        f.column = std::atoi(tail.c_str());
    } else {
        f.path = arg.substr(0, c1);
        f.line = std::atoi(tail.c_str());
    }
    return f;
}

}  // namespace

int main(int argc, char **argv) {
    // only the messages: the numbers in settings and files keep the C locale
    setlocale(LC_MESSAGES, "");
    bindtextdomain("ede-ide", EDE_IDE_LOCALE_DIR);
    bind_textdomain_codeset("ede-ide", "UTF-8");
    textdomain("ede-ide");

    std::vector<FileArg> files;
    bool none = false;
    std::string session;
    std::string named_file;  // -f
    int named_line = 0;      // -l
    int pending_line = 0;    // +LINE

    int i = 1;
    // The value of "-x VALUE", "--long VALUE" or "--long=VALUE".
    auto value_of = [&](const std::string &a, const char *s, const char *l, std::string &out) {
        const std::string eq = std::string(l) + "=";
        if (a.starts_with(eq)) {
            out = a.substr(eq.size());
            i++;
            return true;
        }
        if ((a == s || a == l) && i + 1 < argc) {
            out = argv[i + 1];
            i += 2;
            return true;
        }
        return false;
    };
    while (i < argc) {
        std::string a = argv[i];
        std::string v;
        if (a == "-v" || a == "--version") {
            print_version();
            return 0;
        }
        if (a == "-h" || a == "-?" || a == "--help" || a == "--usage") {
            print_help();
            return 0;
        }
        if (a == "-n" || a == "--none" || a == "--new-session") {
            none = true;
            i++;
            continue;
        }
        if (value_of(a, "-s", "--session", v)) {
            session = v;
            continue;
        }
        if (value_of(a, "-f", "--file", v)) {
            named_file = v;
            continue;
        }
        if (value_of(a, "-l", "--line", v)) {
            named_line = std::atoi(v.c_str());
            continue;
        }
        if (a == "--") {
            for (i++; i < argc; i++)
                files.push_back({argv[i]});
            break;
        }
        if (a.size() > 1 && a[0] == '+' && a.find_first_not_of("0123456789", 1) == std::string::npos) {
            pending_line = std::atoi(a.c_str() + 1);
            i++;
            continue;
        }
        if (a.size() > 1 && a[0] == '-') {
            // FLTK's own options (-geometry, -scheme...) first: they share first letters.
            if (Fl::arg(argc, argv, i) != 0)
                continue;  // Fl::arg advanced i
            // A value written together with its letter: -l12, -fFILE, -sFILE.
            const std::string rest = a.substr(2);
            if (a[1] == 'l' && !rest.empty() && rest.find_first_not_of("0123456789") == std::string::npos)
                named_line = std::atoi(rest.c_str());
            else if (a[1] == 'f' && !rest.empty())
                named_file = rest;
            else if (a[1] == 's' && !rest.empty())
                session = rest;
            else {
                std::fprintf(stderr, _("ede-ide: unknown option %s\n"), a.c_str());
                print_help();
                return 2;
            }
            i++;
            continue;
        }
        FileArg f = parse_file_arg(a);
        if (pending_line > 0) {
            f.line = pending_line;
            pending_line = 0;
        }
        files.push_back(f);
        i++;
    }
    if (none)
        files.clear();
    if (!named_file.empty()) {
        FileArg f = parse_file_arg(named_file);
        if (named_line > 0)
            f.line = named_line;
        files.push_back(f);  // last, so it is the one shown
    } else if (named_line > 0 && !files.empty() && files.front().line == 0) {
        files.front().line = named_line;
    }

    std::signal(SIGPIPE, SIG_IGN);
    Fl::visual(FL_DOUBLE | FL_INDEX);
    Fl::get_system_colors();
#ifdef EDE_ROUNDED
    edelib::rounded_corners_from_settings();
#endif
    Fl::use_high_res_GL(0);

    glimmer::App &app = glimmer::App::instance();
    app.init();
    for (const auto &dir : glimmer::data_dirs("icons")) {
        Fl_PNG_Image icon((dir + "/ede-ide-48.png").c_str());
        if (icon.w() > 0) {
            Fl_Window::default_icon(&icon);  // FLTK keeps a copy
            break;
        }
    }
    for (const auto &e : app.language_errors())
        std::fprintf(stderr, _("ede-ide: %s\n"), e.c_str());

    glimmer::EditorWindow *win = app.new_window();
    win->show();
    if (!session.empty())
        win->load_session(session);
    for (const auto &f : files)
        win->open_file(f.path, f.line, f.column);
    if (files.empty() && session.empty() && !none && app.settings().restore_session)
        win->load_session(app.last_session_file(), true);
    if (win->document_count() == 0)
        win->new_document();

    int ret = Fl::run();
    app.shutdown();
    return ret;
}
