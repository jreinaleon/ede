#include "envinfo.h"

mstr EnvInfo::mame_exec("xmame.x11");
mstr EnvInfo::homedir("");
mstr EnvInfo::gamelist_file("gamesdb");
mstr EnvInfo::mquery_cmd("xmame.x11 -li");
mstr EnvInfo::sys_wide_dir("/usr/lib/xmame/");

bool EnvInfo::write_enabled = false;

int fd_null;
