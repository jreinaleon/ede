// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// epad: the plain text editor of EDE. One window, one file: the window of ede-editor-core.

#include <edelib/Nls.h>
#include <config.h>

#include "Ask.h"
#include "PadWindow.h"

#include <FL/Fl.H>
#include <edelib/Ede.h>

#include <cstdio>
#include <cstring>

namespace {

void print_help() {
    puts(_("Usage: epad [FILE]"));
    puts(_("Plain text editor of EDE."));
}

}  // namespace

int main(int argc, char **argv) {
    EDE_APPLICATION("epad");

    const char *file = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            print_help();
            return 0;
        }
        if ((argv[i][0] == '-' && argv[i][1]) || file) {
            fprintf(stderr, _("epad: unexpected argument %s\n"), argv[i]);
            return 2;
        }
        file = argv[i];
    }

    glimmer::PadWindow win(720, 520,
                           {"epad", std::string(EDE_PROGRAM_VERSION) + "\n" + _("Plain text editor of EDE."), "", ""});
    win.build();
    glimmer::set_dialog_window([&win]() -> Fl_Window * { return &win; });
    win.show();
    if (file)
        win.open_file(file);
    int ret = Fl::run();
    glimmer::set_dialog_window(nullptr);
    return ret;
}
