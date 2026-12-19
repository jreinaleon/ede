#define _GNU_SOURCE 1

#include <efltk/fl_ask.h>

#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include <termios.h>

#include <vector>

#include "output_win.h"
#include "mamestart.h"
#include "mameout.h"
#include "envinfo.h"
#include "mstr.h"

static Fl_Widget *thewin = 0;
static pid_t gpid;
static volatile bool gstart = false;
static volatile bool timeout_on;

static void
exec_failed_callback (void *)
{
  fl_alert ("Cannot execute \"%s\" ! " \
	    "Check if the program is in your current PATH and it is " \
	    "executable.", EnvInfo::mame_exec.cstr());
}

static void
mameout_callback (void *)
{
  sigset_t io_block;

  sigemptyset (&io_block);
  sigaddset (&io_block, SIGIO);
  sigaddset (&io_block, SIGCHLD);
  sigprocmask (SIG_BLOCK, & io_block, 0);

  if (! thewin)
    msg_buffer.append("END OF OUTPUT\r\n");

  msg_buffer_elab ();

  timeout_on = false;

  sigprocmask (SIG_UNBLOCK, &io_block, 0);
}

static void
game_term_handler (int sn)
{
  int chld_status;

  waitpid (gpid, &chld_status, WNOHANG | WUNTRACED);

  if (WIFEXITED(chld_status) || WIFSIGNALED(chld_status))
    {
      if (WIFEXITED(chld_status) && WEXITSTATUS(chld_status) == 128)
	{
	  Fl::add_timeout (0.15, exec_failed_callback);
	}

      gstart = false;
      if (thewin)
	{
	  thewin->activate();
	  thewin = 0;
	}
      signal (SIGIO, SIG_IGN);
      close (mameout);

      if (! timeout_on)
	{
	  Fl::add_timeout (0.1, mameout_callback);
	  timeout_on = true;
	}
    }
}

static void
add_option (std::vector<const char *> &args, const mame_opt &p,
	    const mstr &val)
{
  mstr op;
  const char *a;

  if (p.type == BY_VALUE)
    {
      op = "-";
      op.append(p.shortnm);

      a = strdup (op.cstr());
      args.push_back(a);
      a = strdup (val.cstr());
      args.push_back(a);
    }
  else if (p.type == YES_NO)
    {
      op = (mstrcmp (val, "0") == 0 ? "-no" : "-");
      op.append(p.shortnm);
      a = strdup (op.cstr());
      args.push_back(a);
    }
  else
    {
      if (mstrcmp (val, "1") == 0)
	{
	  op = "-";
	  op.append(p.shortnm);
	  a = strdup(op.cstr());
	  args.push_back(a);
	}
    }
}

static void
sigio_handler (int sn)
{
  char buf[128];
  int nr;

  while (1)
    {
      errno = 0;
      nr = read (mameout, buf, 127);
      if (nr <= 0 || errno != 0)
	break;
      buf[nr] = 0;
      msg_buffer.append((const char *) buf);
    }

  if (! timeout_on)
    {
      Fl::add_timeout (0.1, mameout_callback);
      timeout_on = true;
    }
}

static int
get_pty ()
{
  int fd;
  fd = getpt();
  if (fd)
    {
      if (grantpt(fd) == 0 && unlockpt(fd) == 0)
	ttydev = ptsname(fd);

      fcntl(fd, F_SETOWN, getpid());
      fcntl(fd, F_SETFL, O_ASYNC | O_NONBLOCK);
    }

  return fd;
}

void
start_game (Fl_Widget *mbox, GameDescr *gd, quicklist &ql)
{
  const char * pname = EnvInfo::mame_exec.cstr();
  const char * ngame = (gd ? gd->sname : 0);
  quicklist needed_opt(current_opt);
  struct sigaction child_act;
  sigset_t block_mask;

  quicklist::iterator ap;
  for (ap = ql.begin(); ap != ql.end(); ap++)
    needed_opt[ap->first] = ap->second;

  if (gd == 0 || stdopt == 0)
    return;

  msg_buffer.clear();
  text_buffer.text("");

  sigemptyset (&block_mask);
  sigaddset (&block_mask, SIGIO);
  child_act.sa_handler = game_term_handler;
  child_act.sa_mask = block_mask;
  child_act.sa_flags = SA_RESTART;
  sigaction (SIGCHLD, &child_act, NULL);

  mameout = get_pty ();

  if (mameout)
    {
      signal (SIGIO, sigio_handler);
      timeout_on = false;
    }
  else
    fl_alert ("Cannot get a terminal device");


  gstart = true;

  gpid = fork ();
  if (gpid == 0)
    {
      std::vector<const char *> narg;
      quicklist::iterator p;
      int ttyfd;

      setsid();

      ttyfd = open (ttydev, O_RDWR);

      if (ttyfd)
	{
          struct termios settings;
          int result;
     
          result = tcgetattr (ttyfd, &settings);

	  // the following two lines seems to be non-necessary
	  settings.c_lflag |= ICANON;
	  result = tcsetattr (ttyfd, TCSANOW, &settings);
	  
	  dup2 (ttyfd, STDOUT_FILENO);
	  dup2 (ttyfd, STDERR_FILENO);

	  close (ttyfd);

	  signal (SIGTTOU, SIG_DFL);
	}

      narg.push_back(pname);

      for (p = needed_opt.begin(); p != needed_opt.end(); p++)
	{
	  const mstr *curr_val = get_current_opt_value(p->first, true);

	  // the key is the null string for the "other" options
	  if (p->first[0] == 0)
	    {
	      const char *ptr, *p2;
	      int len;

	      ptr = p->second.cstr();
	      do {
		while (*ptr == ' ')
		  ptr++;

		if (*ptr == 0)
		  break;

		p2 = strchr (ptr, ' ');
		len = (p2 ? p2 - ptr : -1);
		mstr opn(ptr,len);
		char *a = strdup(opn.cstr());
		narg.push_back(a);
		ptr = p2;
	      } while (ptr);

	      continue;
	    }

	  if (! curr_val->is_empty())
	    {
	      if (mstrcmp (*curr_val, p->second) == 0)
		continue;
	    }
	  else if (p->second.is_empty())
	    continue;

	  const mame_opt *option = get_mame_option (p->first);
	  if (option)
	    add_option (narg, *option, p->second);
	}

      narg.push_back(ngame);

      const char ** targs;
      int nopt = narg.size();

      targs = new const char *[nopt+1];
      for (int j = 0; j < nopt; j++)
	targs[j] = narg[j];
      targs[nopt] = 0;

      execvp (pname, (char * const *) targs);
      exit (128); // 128 means exec. failed
    }
  else if (gpid < 0)
    {
      fl_alert ("Internal error: Fork failed.");
    }
  else
    {
      sigset_t chld_block;
      
      sleep(1);

      sigemptyset (&chld_block);
      sigaddset (&chld_block, SIGCHLD);
      sigprocmask (SIG_BLOCK, & chld_block, 0);
       
      if (gstart)
	{
	  thewin = mbox;
	  mbox->deactivate ();
	}

      sigprocmask (SIG_UNBLOCK, &chld_block, 0);
    }
}
