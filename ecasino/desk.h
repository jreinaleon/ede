#ifndef __DESK_H__
#define __DESK_H__

#include <efltk/Fl_Window.h>
#include <efltk/Fl_Image.h>

class Desk: public Fl_Widget
{
    protected:
      void draw();
      int handle(int act);
    public:
      Desk(int x,int y,int w,int h,const char *l);
      ~Desk();
};

extern Desk *desk;

#endif
