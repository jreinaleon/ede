#include <stdio.h>

#include <efltk/Fl.h>
#include <efltk/fl_ask.h>
#include <efltk/Fl_Button.h>

#include <signal.h>

#include "emame.h"
#include "callbacks.h"
#include "mameconf.h"
#include "mameout.h"
#include "mamestart.h"
#include "envinfo.h"
#include "db_wait.h"
#include "gamesdb.h"
#include "gameslist.h"
#include "xmame_cfg.h"
#include "general_opt.h"


static void     db_create_timeout_fn    (void *);
static void     usr1_handler            (int s);
static void     app_get_options         (quicklist &ql);


volatile bool db_make_fin;

void
cb_mainwin_exit (Fl_Widget *, void *)
{
  bool cfg_same = (current_opt == user_opt);

  if (! cfg_same)
    {
      int si = fl_ask("Configuration changed. Save ?");
      if (si)
	write_user_config();
    }
  
  write_fmame_config ();

  exit(0);
}

void
cb_init_db (Fl_Widget* m, void* data)
{
  if (! EnvInfo::write_enabled)
    {
      fl_alert ("Cannot write the games DB because there is another " \
		"emame program running..." );
      return;
    }

  if (! db_wait_window)
    db_wait_window = make_db_wait_win();

  main_window->cursor(FL_CURSOR_WAIT);
   
  db_wait_window->show();
  Fl::add_timeout(0.1, db_create_timeout_fn, 0);

  db_make_fin = false;

  signal (SIGUSR1, usr1_handler);
  init_gamelist();
}

void
db_create_timeout_fn (void *)
{
  if (db_make_fin)
    {
      db_wait_window->hide();
      load_games_list(games_browser);
      main_window->cursor(FL_CURSOR_DEFAULT);
    }
  else
    {
      Fl::repeat_timeout(0.1, db_create_timeout_fn, 0);
    }
}

void
usr1_handler (int s)
{
  db_make_fin = true;
}

void
cb_games_browser (Fl_Widget*, void *)
{
  if (Fl::event_clicks())
    start_selected_game();
  else
    setup_game_infos(selected_game(games_browser));
}

void
start_selected_game ()
{
  GameDescr *gd = selected_game(games_browser);

  if (!gd)
    return;

  quicklist ql;
  app_get_options(ql);
  start_game(main_window, gd, ql);
}

void
app_get_options (quicklist &ql)
{
  const char *si = "1", *no = "0";
  const char *vread;
  int ans[4], j;

  for (j = 0; j < 3; j++)
    ans[j] = videob[j]->value();
  ans[3] = audiob[0]->value();

  ql["x11"] = (ans[0] ? si : no);
  ql["ms"]  = (ans[1] ? si : no);
  ql["s"]   = (ans[2] ? "1" : "2");
  ql["snd"] = (ans[3] ? si : no);

  vread = bpp_inp->value();
  if (vread[0] != 0)
    ql["b"] = vread;

  vread = freq_inp->value();
  if (vread[0] != 0 && ans[3])
    ql["sf"] = vread;

  vread = jt_inp->value();
  if (vread[0] != 0)
    ql["jt"] = vread;

  vread = other_inp->value();
  if (vread[0] != 0)
    ql[""] = vread;
}

void
setup_game_infos (GameDescr *g)
{
  static GameDescr gd;

  if (g)
    {
      static char vms[128];

      gd = *g;
      game_title->label(gd.FullName);
      game_title->redraw_label();

      info_box1->label(gd.Manufacturer);
      info_box1->redraw_label();

      info_box2->label(gd.Year);
      info_box2->redraw_label();

      sprintf (vms, "  %i x %i", gd.vm.x, gd.vm.y);
      info_box3->label(vms);
      info_box3->redraw_label();
    }
}

void
set_init_opt ()
{
  const mstr *val;
  char ch;
  int v;

  val = get_current_opt_value("x11");
  ch = (*val)[0];
  v = (ch == '1' ? 1 : 0);
  videob[0]->value(v);

  val = get_current_opt_value("ms");
  ch = (*val)[0];
  v = (ch == '1' ? 1 : 0);
  videob[1]->value(v);

  val = get_current_opt_value("s");
  ch = (*val)[0];
  v = (ch == '2' ? 2 : 1);
  if (v == 1)
    videob[2]->setonly();
  else
    videob[3]->setonly();

  val = get_current_opt_value("b");
  bpp_inp->value(val->cstr());

  val = get_current_opt_value("snd");
  ch = (*val)[0];
  v = (ch == '0' ? 0 : 1);
  audiob[0]->value(v);

  val = get_current_opt_value("sf");
  freq_inp->value(val->cstr());

  val = get_current_opt_value("jt");
  jt_inp->value(val->cstr());
}

void
mopt_init_win ()
{
  Fl_Browser *bro = xm_opt_list;
  
  if (! stdopt)
    return;
  
  Fl_Item_Group* group;
  OptList::iterator p;
  OptList::const_iterator fin = stdopt->end();
  int osec = -1;

  for (p = stdopt->begin(); p != fin; p++)
    {
      if (p->section != osec)
	{
	  const char * section = xm_opt_sect[p->section];
	  osec = p->section;

	  bro->begin();
	  group = new Fl_Item_Group(section);
	  group->set_flag(FL_VALUE);
	  group->begin();
	}

      Fl_Item* i = new Fl_Item(p->full.cstr());
      i->user_data(p->shortnm.cstr());
    }
}

void
cb_opt_list_select (Fl_Browser *w, void *)
{
  Fl_Widget* it = w->item();
  const char *key;

  key = (it ? (const char *) it->user_data() : 0);

  if (key == 0)
    return;

  const mame_opt *option = get_mame_option (key);
  const mstr *val = get_current_opt_value (key);

  select_box_type(option->type);

  if (option->type == BY_VALUE)
    {
      xm_value_inp->value(val->cstr());
    }
  else
    {
      char ch = (*val)[0];
      switch (ch)
	{
	case '1':
	  xm_yes_butt->setonly();
	  break;
	case '0':
	  xm_no_butt->setonly();
	  break;
	default:
	  xm_yesno_def_butt->setonly();
	}
    }

  xm_opt_fullname->value(option->full.cstr());
  xm_opt_shortnm->value(option->shortnm.cstr());
  xm_descr_out->value(option->description.cstr());
}

void
cb_xm_yn_set(Fl_Check_Button* b, void *)
{
  Fl_Browser* br = xm_opt_list;
  Fl_Widget* item = br->child(br->focus_index(), br->focus_level());
  const char *key = (item ? (const char *) item->user_data() : 0);
  const char *opt_value;

  if (key == 0)
    return;

  opt_value = xm_yes_butt->value() ? "1" : \
    (xm_no_butt->value() ? "0" : "");

  quicklist::iterator p;
  const mstr * std_val = get_current_opt_value (key, true);
  
  p = current_opt.find (key);
  
  bool is_null = (opt_value[0] == 0 || mstrcmp(*std_val, opt_value) == 0);
  
  if (p != current_opt.end() && is_null)
    current_opt.erase(p);
  else if (! is_null)
    current_opt[key] = mstr(opt_value);
}

void
cb_xm_bv_set(Fl_Input* w, void *)
{
  Fl_Browser* br = xm_opt_list;
  Fl_Widget* item = br->child(br->focus_index(), br->focus_level());
  const char *key = (item ? (const char *) item->user_data() : 0);

  if (key == 0)
    return;

  mstr opt_value((const char *) w->value());

  quicklist::iterator p;

  p = current_opt.find (key);

   if (p != current_opt.end() && opt_value.is_empty())
     current_opt.erase(p);
   else if (! opt_value.is_empty())
     current_opt[key] = opt_value;
}

void
cb_opt_done(Fl_Widget *,void *)
{
  EnvInfo::mame_exec     = (const char *) gen_xmame_exec->value();
  EnvInfo::sys_wide_dir  = (const char *) gen_xmame_root->value();
  
  gen_options_win->hide();
}
