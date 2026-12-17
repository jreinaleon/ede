#ifndef CALLBACKS_H
#define CALLBACKS_H

#include <efltk/Fl.h>
#include <efltk/Fl_Check_Button.h>
#include <efltk/Fl_Input.h>
#include <efltk/Fl_Browser.h>

#include <map>

#include "mstr.h"
#include "mameconf.h"

class MameUI;
class GamesList;
class GameDescr;

extern volatile bool db_make_fin;

extern void     cb_mainwin_exit         (Fl_Widget *w, void *);
extern void     cb_init_db              (Fl_Widget* m, void *);
extern void     setup_game_infos        (GameDescr *g);
extern void     start_selected_game     ();
extern void     cb_games_browser        (Fl_Widget* b, void *);
extern void     set_init_opt            ();
extern void     mopt_init_win           ();
extern void     cb_opt_list_select      (Fl_Browser *w, void *);
extern void     cb_xm_yn_set            (Fl_Check_Button*, void *);
extern void     cb_xm_bv_set            (Fl_Input*, void *);
extern void     cb_opt_done             (Fl_Widget *,void *);

#endif
