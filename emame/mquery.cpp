#define _GNU_SOURCE 1

#include <efltk/fl_ask.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#include <set>

#include "mquery.h"
#include "envinfo.h"
#include "mameconf.h"

#ifndef MIN
#define MIN(x,y) ((x) <= (y) ? (x) : (y))
#endif

using namespace std;

static const char *loc_rompath;
static pid_t mame_lst_pid;

struct optterm {
  const char *sh, *full;
  enum option_tp type;
  int sect;
  const char *descr;
};

OptList *stdopt = 0;
quicklist sys_wide_opt, user_opt, current_opt;

#include "xm_options.h"


static void parse_line (vector<GameDescr> &lista, GameDescr &gd,
			const char *line);


const mstr *
get_current_opt_value (const char *sn, bool get_default)
{
  quicklist::iterator p;

  if (get_default)
    {
      p = user_opt.find(sn);
      if (p != user_opt.end())
	return (& p->second);
    }
  else
    {
      p = current_opt.find(sn);
      if (p != current_opt.end())
	return (& p->second);
    }

  p = sys_wide_opt.find(sn);
  if (p != sys_wide_opt.end())
    return (& p->second);

  return mstr::null;
}

const mame_opt *
get_mame_option (const char *key)
{
  OptList::iterator p;
  OptList::const_iterator f = stdopt->end();

  for (p = stdopt->begin(); p != f; p++)
    {
      if (mstrcmp (p->shortnm, key) == 0)
	break;
      if (mstrcmp (p->full, key) == 0)
	break;
    }

  return (p == f ? 0 : (const mame_opt *) &(*p));
}

int
write_user_config ()
{
  bool errore = false;
  mstr error_msg;
  mstr base(EnvInfo::homedir);
  struct stat info;

  if (! EnvInfo::write_enabled)
    {
      fl_alert ("Cannot write \".xmamerc\" because there is another " \
		"emame program running...");
      return false;
    }  

  base.append("/.xmame");

  errno = 0;
  stat (base.cstr(), &info);
  if (errno == EACCES)
    {
      error_msg = "Cannot access to the \".xmame\" directory";
      errore = 1;
    }
  else if (errno == ENOENT)
    {
      int rval = mkdir (base.cstr(), S_IRWXU | S_IRGRP | \
			S_IXGRP | S_ISGID | S_IROTH | S_IXOTH);
      if (rval != 0)
	{
	  error_msg = "Cannot create the \".xmame\" directory";
	  errore = 1;
	}
    }

  if (! errore)
    {
      base.append("/");

      mstr filename(base);
      filename.append("xmamerc");

      for (int i = 0; i < 2; i++)
	{
	  FILE *cfg_file = fopen (filename.cstr(), "w");

	  if (cfg_file)
	    {
	      quicklist::iterator p;
	      for (p = current_opt.begin(); p != current_opt.end(); p++)
		{
		  const mame_opt *opt = get_mame_option (p->first);
		  bool bv = (opt->section == 4);
		  bool scrivi = (i == 0 ? !bv : bv);
		  if (scrivi)
		    fprintf (cfg_file, "%-8s %s\n", p->first,
			     p->second.cstr());
		}
	      fclose (cfg_file);
	    }
	  else
	    {
	      char buf[128];
	      filename.cut(64);
	      sprintf (buf, "Cannot write the file %s!", filename.cstr());
	      error_msg = (const char *) buf;
	      errore = 1;
	      break;
	    }

	  filename = base;
	  filename.append("xmame-x11rc");
	}
    }

  if (errore)
    fl_alert ("%s", error_msg.cstr());

  return (! errore);
}

static void
cfg_parse (FILE *f, quicklist &value)
{
  char key[64], sval[1024];
  pair<const char *, mstr> pv;
  int rv;

  do {
    rv = fscanf (f, " %63s %1023s \n", key, sval);
    if (rv == 2)
      {
	const mame_opt *p;

	p = get_mame_option (key);

	if (p)
	  {
	    pv.first = p->shortnm.cstr();
	    pv.second = (const char *) sval;
	    value.insert(pv);
	  }
      }
  } while (rv != EOF);
}

bool
write_fmame_config ()
{
  if (! EnvInfo::write_enabled)
    return false;

  int rv;
  rv = config->set("Main", "Mame Command", EnvInfo::mame_exec.cstr());
  rv = config->set("Main", "Mame Root Directory",
		   EnvInfo::sys_wide_dir.cstr());

  if (config->is_changed())
    config->flush();

  return true;
}

static void
fmame_acquire_lock (int fd)
{
  struct flock mlock;

  mlock.l_type = F_WRLCK;
  mlock.l_whence = SEEK_SET;
  mlock.l_start = mlock.l_len = 0;

  if (fcntl (fd, F_SETLK, &mlock) != -1)
    EnvInfo::write_enabled = true;
}

void
read_mame_config ()
{
  FILE *fconfig;
  const char *swpref = EnvInfo::sys_wide_dir.cstr();
  const char *pref = "/.xmame/";
  mstr cfg[4];

  if (stdopt)
    stdopt->erase(stdopt->begin(), stdopt->end());
  else
    stdopt = new OptList;

  for (int k = 0; k < NOPT; k++)
    {
      struct optterm *o = & optlst[k];
      mame_opt opt(o->sh, o->full, o->descr);
      opt.type = o->type;
      opt.section = o->sect;

      stdopt->push_back(opt);
    }

  for (int k = 0; k < 4; k++)
    {
      const char *n1 = "xmamerc";
      const char *n2 = "xmame-x11rc";

      cfg[1] = cfg[0] = swpref;
      cfg[0].append(n1);
      cfg[1].append(n2);

      cfg[3] = cfg[2] = EnvInfo::homedir;
      cfg[2].append(pref);
      cfg[3].append(pref);
      cfg[2].append(n1);
      cfg[3].append(n2);
    }

  for (int k = 0; k < 4; k++)
    {
      fconfig = fopen(cfg[k].cstr(), "r");
      if (fconfig)
	{
	  cfg_parse (fconfig, k < 2 ? sys_wide_opt : user_opt);
	  fclose (fconfig);
	}
    }

  const char* cfg_name = config->filename();
  FILE *fcfg = fopen (cfg_name, "r+");
  if (fcfg)
    {
      int fd = fileno (fcfg);

      if (fd >= 0)
	{
	  struct flock mlock;

	  mlock.l_type = F_RDLCK;
	  mlock.l_whence = SEEK_SET;
	  mlock.l_start = mlock.l_len = 0;
      
	  fcntl (fd, F_GETLK, &mlock);

	  if (mlock.l_type == F_UNLCK)
	    fmame_acquire_lock (fd);
	}
    }

  char buffer[256];
  int rv;

  rv = config->get("Main", "Mame Command", buffer,
		   "xmame.x11", 256);
  EnvInfo::mame_exec = buffer;

  rv = config->get("Main", "Mame Root Directory", buffer,
		   "/usr/lib/xmame/", 256);
  EnvInfo::sys_wide_dir = buffer;

  current_opt = user_opt;
}

// 0 - none, 1 - dir, 2 - regular file
static int
file_is_dir_or_reg (const struct dirent *d)
{
  switch (d->d_type)
    {
    case DT_REG:
      return 2;
    case DT_DIR:
      return 1;
    case DT_UNKNOWN:
      struct stat info;
      mstr nm(loc_rompath);

      nm.append("/");
      nm.append(d->d_name);
      stat (nm.cstr(), &info);

      if (S_ISDIR(info.st_mode))
	return 1;
      else if (S_ISREG(info.st_mode))
	return 2;
    }

  return 0;
}

void
find_roms (const mstr &rompath, vector<GameDescr> &lista)
{
  set<mstr, mstr::alphacmp> found;
  DIR *dp;
  struct dirent *ep;

  loc_rompath = rompath.cstr();

  dp = opendir (rompath.cstr());

  if (dp != NULL)
    {
      while ( (ep = readdir (dp)) )
	{
	  char *p;
	  int caso;
	  mstr key;
	  const char *name = ep->d_name;

	  caso = file_is_dir_or_reg (ep);
      
	  if (caso == 1)
	    found.insert ((mstr) name);
	  else if (caso == 2)
	    {
	      p = strstr (name, ".zip");
	      if (p)
		{
		  int len = (p-name <= 8 ? p-name : 8);
		  
		  key = mstr(name, len);
		  found.insert (key);
		}
	    }
	}
    }

  vector<GameDescr>::iterator it;
  set<mstr, mstr::alphacmp>::const_iterator fine = found.end();
  it = lista.begin();
  while (it != lista.end())
    {
      set<mstr, mstr::alphacmp>::iterator ce = found.find(it->sname);
      it->present = (ce == fine ? false : true);
      it ++;
    }
}

void
parse_line (vector<GameDescr> &lista, GameDescr &gd, const char *line)
{
  int rv;
  char const * p = line;
  char sbuf[256];

  while (*p == ' ')
    p++;
  if (strncmp(p, "game (", 6) == 0)
    {
      if (gd.sname[0])
	{
	  lista.push_back(gd);
	  gd.blank();
	}
      return;
    }
  else if (strncmp(p, "\trom", 4) == 0 || \
	   strncmp(p, "\tdipswitch", 10) == 0)
    return;

  rv = sscanf (line, "\tname %8s", sbuf);
  if (rv == 1)
    {
      strcpy (gd.sname, sbuf);
      return;
    }
  rv = sscanf (line, "\tdescription \"%63[^\"]", sbuf);
  if (rv == 1)
    {
      strcpy (gd.FullName, sbuf);
      return;
    }
  rv = sscanf (line, "\tyear %4s", sbuf);
  if (rv == 1)
    {
      strcpy (gd.Year, sbuf);
      return;
    }
  rv = sscanf (line, "\tmanufacturer \"%63[^\"]", sbuf);
  if (rv == 1)
    {
      strcpy (gd.Manufacturer, sbuf);
      return;
    }
  int ax, ay;
  rv = sscanf (line, "\tvideo ( screen %*s orientation "
	       "%*s x %i y %i colors %*i freq %*f",
	       &ax, &ay);
  if (rv == 2)
    gd.vm = VideoMode(ax, ay);
}

void
mame_query (vector<GameDescr> &lista)
{
  int tpipe[2];

  if (pipe (tpipe))
    return;

  signal (SIGCHLD, SIG_IGN);

  mame_lst_pid = fork ();
  if (mame_lst_pid == (pid_t) 0)
    {
      char *mexec;

      mexec = EnvInfo::mame_exec.cstr();

      close (tpipe[0]);
      dup2 (tpipe[1], STDOUT_FILENO);
      dup2 (fd_null, STDERR_FILENO);
      close (tpipe[1]);

      execlp (mexec, mexec, "-li", 0);

      _exit(0);
    }
  else if (mame_lst_pid < 0)
    {
      fputs ("Internal error: Fork failed.", stderr);
    }
  else
     {
	int residual;
	size_t buf_size;
	ssize_t nb;
	char *buffer, *base, *nl, *ptr;
	GameDescr gd;
	
	close (tpipe[1]);

	buf_size = 4 * 1024;
	buffer = new char[buf_size];
	
	residual = 0;
	ptr = buffer;
	for (;;)
	  {
	     nb = read (tpipe[0], ptr, (buf_size - 1) - residual);
	     if (nb >= 0)
	       ptr[nb] = 0;

	     if (nb == 0)
	       {
		  if (gd.sname[0])
		    lista.push_back(gd);
		  break;
	       }

	     base = buffer;
	     while ((nl = strchr (base, '\n')))
	       {
		  char linea[128];
		  int nc = MIN(nl - base + 1, 127);
	      
		  strncpy (linea, base, nc);
		  linea[nc] = 0;

		  parse_line (lista, gd, linea);

		  base = nl + 1;
	       }

	     residual += nb - (base - buffer);
	     if (base > buffer)
	       memmove (buffer, base, residual);

	     ptr = buffer + residual;
	  }

	delete[] buffer;
	close (tpipe[0]);

	if (! stdopt)
	  read_mame_config();

	const mstr *rompath = get_current_opt_value("rp");
	find_roms (*rompath, lista);
    }
}
