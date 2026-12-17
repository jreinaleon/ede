#include <unistd.h>
#include <fcntl.h>

#include "emame.h"
#include "envinfo.h"
#include "mameconf.h"

// Windows needs to be initialized to 0. Efluid doesn't do that.
Fl_Window* main_window = 0;
Fl_Window* db_wait_window = 0;
Fl_Window* about_window = 0;
Fl_Window* gen_options_win = 0;
Fl_Window* output_win = 0;
Fl_Window* mame_cfg_win = 0;

Fl_Config* config;

int
main() 
{
  fd_null = open ("/dev/null", O_RDWR);

  if (fd_null < 0)
    fd_null = STDERR_FILENO;

  EnvInfo::homedir = getenv ("HOME");

  config = new Fl_Config("Francesco Abbate", "emame");

  main_window = make_main_window();
  main_window->show();
  Fl::run();
  return 0;
}
