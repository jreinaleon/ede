#include <efltk/Fl.h>
#include <efltk/Fl_Locale.h>
#include <efltk/fl_ask.h>

#include "mainwindow.h"
#include "cards.h"

#ifndef _WIN32
char card_path[256]=PREFIX"/share/ede/apps/ecasino/cards/";
#endif

int main(int argc,char *argv[])
{
#ifndef _WIN32
    fl_init_locale_support("ecasino", PREFIX"/share/locale");
    if (!init_cards(card_path))
#else
	if (!init_cards("./cards/"))
#endif
    {
        fl_alert(_("Error loading cards!"));
        return -1;
    }


    Fl_Window *w=make_window();
    w->size_range(480,400);
    w->show(argc,argv);

    init_boxes();
    //init_game();

    return Fl::run();
}

