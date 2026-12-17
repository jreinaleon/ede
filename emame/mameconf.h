#ifndef MAMECONF_H /* -*- mode: C++; -*- */
#define MAMECONF_H

#include <efltk/Fl_Config.h>

#include <sys/types.h>
#include <string.h>
#include <map>
#include <vector>

#include "mstr.h"

enum option_tp {
  BY_VALUE,
  YES_NO,
  ENABLE
};

struct mame_opt {
  mstr shortnm;
  mstr full;
  mstr description;
  enum option_tp type;
  int section;

  mame_opt() : type(BY_VALUE), section(0) {};
  mame_opt(const char *s, const char *f, const char *d) :
    shortnm(s), full(f), description(d) {};
};

typedef std::vector<mame_opt> OptList;

typedef std::map<const char *, mstr, mstr::mystrcmp> quicklist;

extern OptList *stdopt;
extern quicklist sys_wide_opt, user_opt, current_opt;
extern const char *xm_opt_sect[];

extern Fl_Config* config;

extern int  write_user_config ();
extern bool write_fmame_config ();

// returns the option whose short name or full name is "key"
extern const mame_opt * get_mame_option         (const char *key);

extern const mstr *     get_current_opt_value   (const char *shortnm,
						 bool get_default = false);

#endif
