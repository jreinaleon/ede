#ifndef ENVINFO_H
#define ENVINFO_H

#include "mstr.h"

namespace EnvInfo {
  extern mstr mame_exec;
  extern mstr homedir;
  extern mstr gamelist_file;
  extern mstr mquery_cmd;
  extern mstr sys_wide_dir;
  extern bool write_enabled;
};

extern int fd_null; /* /dev/null file descriptor */

#endif
