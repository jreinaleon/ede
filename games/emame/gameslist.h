#ifndef GAMESLIST_H
#define GAMESLIST_H

#include <sys/types.h>

#include <efltk/Fl.h>
#include <efltk/Fl_Browser.h>

#include <vector>

#include "gamedescr.h"

extern std::vector<GameDescr> games_list;

extern void             load_games_list         (Fl_Browser* b);
extern GameDescr*       selected_game           (Fl_Browser* b);

#endif
