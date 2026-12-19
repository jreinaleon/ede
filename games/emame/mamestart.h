#ifndef MAMESTART_H
#define MAMESTART_H

#include <efltk/Fl.h>
#include <efltk/Fl_Widget.h>

#include "emame.h"
#include "gamedescr.h"
#include "mameconf.h"

extern void             start_game      (Fl_Widget *mbox, GameDescr *gd,
					 quicklist &ql);

#endif
