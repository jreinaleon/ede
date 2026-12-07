// ede-glimmer: code editor for EDE, inspired by Glimmer.
// 1.1 skeleton: --version and a bare editor window.

#include "config.h"

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Editor.H>

#if HAVE_EDELIB
#include <edelib/Version.h>
#endif

#include <cstdio>
#include <cstring>

static void print_version() {
    std::printf("ede-glimmer %s (FLTK %d.%d.%d", EDE_GLIMMER_VERSION,
                FL_MAJOR_VERSION, FL_MINOR_VERSION, FL_PATCH_VERSION);
#if HAVE_EDELIB
    std::printf(", edelib %s", EDELIB_VERSION);
#else
    std::printf(", without edelib");
#endif
    std::printf(")\n");
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--version") == 0) {
            print_version();
            return 0;
        }
    }

    Fl_Double_Window win(800, 600, "ede-glimmer");
    Fl_Text_Buffer buf;
    Fl_Text_Editor editor(0, 0, win.w(), win.h());
    editor.buffer(&buf);
    editor.textfont(FL_COURIER);
    win.resizable(editor);
    win.end();
    win.show(argc, argv);
    return Fl::run();
}
