// SPDX-License-Identifier: GPL-2.0-or-later
// Message boxes and the callbacks of the menu and the dialogs.

#ifndef EXBILL_DIALOGS_H
#define EXBILL_DIALOGS_H

#include "i18n.h"

#include <FL/Fl_Widget.H>

// Shows a translated text as it is (never used as a format string).
void message_text(const char *text);

// Yes/No question; true when the user answers Yes.
bool ask_text(const char *text);

void timer_eh(void *client_data);

void cb_newgame(Fl_Widget *o, void *);
void cb_pause(Fl_Widget *o, void *);
void cb_level(Fl_Widget *o, void *);
void cb_highscore(Fl_Widget *o, void *);
void cb_quit(Fl_Widget *o, void *);

void cb_story(Fl_Widget *o, void *);
void cb_rules(Fl_Widget *o, void *);
void cb_about(Fl_Widget *o, void *);

#endif
