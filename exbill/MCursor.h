#ifndef X11_MCURSOR_H
#define X11_MCURSOR_H

#include <efltk/Fl.h>
#include <efltk/Fl_Pixmap.h>
#include <efltk/x.h>


class MCursor {
public:
	static const int SEP_MASK = 0;
	static const int OWN_MASK = 1;
	Fl_Pixmap* cursor;
	void load(const char *name, int masked);
	MCursor(){};
};

#endif
