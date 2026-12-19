#include "gameslist.h"
#include "gamesdb.h"
#include "mstr.h"
#include "mquery.h"
#include "emame.h"

#include <efltk/Fl_Item.h>
#include <efltk/Fl_Item_Group.h>

using namespace std;

vector<GameDescr> games_list;

void
load_games_list (Fl_Browser* b)
{
  unsigned int j;
  bool rimanda = false;
   
   if (! main_window)
     rimanda = true;
   else rimanda = ! main_window->shown();

 if (rimanda)
     {
	Fl::add_timeout(0.05, (Fl_Timeout_Handler)load_games_list, b);
	return;
     }
   
  get_gamelist (games_list);
  const mstr *rp = get_current_opt_value("rp");
  find_roms (*rp, games_list);

  b->clear();
  b->begin();

  Fl_Item_Group* group = new Fl_Item_Group("Available");
  group->set_flag(FL_VALUE);
  group->begin();

  for (j = 0; j < games_list.size(); j++)
    {
      GameDescr& g = games_list[j];
      if (g.present)
	{
	  Fl_Item *it = new Fl_Item(g.sname);
	  it->user_data((void*) &g);
	}
    }

  b->begin();
  group = new Fl_Item_Group("Not Available");
  group->set_flag(FL_VALUE);
  group->begin();

  for (j = 0; j < games_list.size(); j++)
    {
      GameDescr& g = games_list[j];
      if (! g.present)
	{
	  Fl_Item *it = new Fl_Item(g.sname);
	  it->user_data((void*) &g);
	}
    }
}

GameDescr*
selected_game (Fl_Browser* b)
{
  Fl_Widget* it = b->child(b->focus_index(), b->focus_level());
  return (it ? (GameDescr*) it->user_data() : 0);
}
