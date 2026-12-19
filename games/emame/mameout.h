#ifndef MAMEOUT_H
#define MAMEOUT_H

#include <efltk/Fl_Text_Buffer.h>

#include <vector>
#include "mstr.h"

extern void msg_buffer_elab ();

extern mstr msg_buffer;
extern Fl_Text_Buffer text_buffer;

extern int mameout;
extern const char *ttydev;

#endif
