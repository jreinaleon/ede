#ifndef X11_PICTURE_H
#define X11_PICTURE_H

#include <efltk/Fl.h>
#include <efltk/Fl_Image.h>
#include <efltk/filename.h>
#include <efltk/fl_ask.h>
#include <efltk/x.h>
#include "x11.h"

extern BillDrawing* field;

class Picture {
  char **_s_data;
  int sizeof_s_data;
  int numlines;
  int load_file(const char *name);
public:
  Fl_Image* pix;
  int width;
  int height;

  void draw (int x, int y){if(pix!=NULL){pix->draw(x,y);}};
  void draw_centred(int x,int y){draw(x-width/2,y-height/2);};
  void load(const char *name, int index=-1);
};

#endif
