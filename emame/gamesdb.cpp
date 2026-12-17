#define _GNU_SOURCE 1

#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdio.h>
#include <zlib.h>

#include <algorithm>

#include "gamesdb.h"
#include "mquery.h"
#include "envinfo.h"

using namespace std;

static pid_t update_pid, parent_pid;

class gdescr_cmp {
public:
  bool operator()(GameDescr a, GameDescr b) {
    return (strcmp(a.sname, b.sname) < 0);
  };
};

static void
gamelist_finish (int sn)
{
  int status;
  waitpid (update_pid, &status, WUNTRACED | WNOHANG);
  if (!WIFEXITED(status) && !WIFSIGNALED(status))
     signal (SIGCHLD, gamelist_finish);
  else
    kill (parent_pid, SIGUSR1);
}

void
init_gamelist ()
{
  parent_pid = getpid();
   
  signal (SIGCHLD, gamelist_finish);
   
  update_pid = fork();

  if (update_pid == 0)
    {
      mstr fn(EnvInfo::homedir);
      fn.append("/.ede/apps/emame/");
      fn.append(EnvInfo::gamelist_file);

      vector<GameDescr> lst;
      mame_query (lst);
      sort (lst.begin(), lst.end(), gdescr_cmp());

      fn.append(".gz");
      gzFile dbf = gzopen (fn.cstr(), "wb6");

      vector<GameDescr>::iterator p;
      if (dbf)
	{
	  p = lst.begin();
	  while (p != lst.end())
	    {
	      mstr linea;
	      buf_encode (*p, linea);
	      gzprintf (dbf, "%s\n", linea.cstr());
	      p ++;
	    }

	  gzclose (dbf);
	}

      _exit(0);
    }
}

void
get_gamelist (vector<GameDescr> &lst)
{
  lst.erase (lst.begin(), lst.end());

  mstr fn(EnvInfo::homedir);
  fn.append("/.ede/apps/emame/");
  fn.append(EnvInfo::gamelist_file);

  fn.append(".gz");
  gzFile dbf = gzopen (fn.cstr(), "rb");

  if (! dbf)
    return;

#define LN_BUF_SZ 256
  char buffer[LN_BUF_SZ];
  mstr linea;
  GameDescr gd;

  while (gzgets (dbf, buffer, LN_BUF_SZ) != Z_NULL)
    {
      linea = (const char *) buffer;
      buf_decode (gd, linea);
      if (gd.sname[0])
	lst.push_back (gd);
    }

  gzclose (dbf);
}
