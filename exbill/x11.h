#ifndef X11_WIDGETS_H
#define X11_WIDGETS_H

#include <efltk/Fl.h>
#include <efltk/Fl_Window.h>
#include <efltk/Fl_Double_Window.h>
#include <efltk/Fl_Menu_Bar.h>
#include <efltk/Fl_Button.h>
#include <efltk/Fl_Input.h>
#include <efltk/Fl_Return_Button.h>
#include <efltk/Fl_Box.h>
#include <efltk/fl_ask.h>
#include <efltk/fl_draw.h>
#include <efltk/Fl_Locale.h>


#define OK	1
#define CANCEL	2
void timer_eh(void* client_data);

void cb_newgame(Fl_Widget*o,void*);
void cb_pause(Fl_Widget*o,void*);
void cb_level(Fl_Widget*o,void*);
void cb_highscore(Fl_Widget*o,void*);
void cb_quit(Fl_Widget*o,void*);

void cb_story(Fl_Widget*o,void*);
void cb_rules(Fl_Widget*o,void*);
void cb_about(Fl_Widget*o,void*);

class BillDrawing : public Fl_Double_Window{
public:
    char hscore[2048];
    int timer;
    int playing;

    void restart_timer()
    {	if(timer==0)
	{	timer = 1;
		Fl::add_timeout(0.250,timer_eh,NULL); //250 ms
	}
    } 

    void pause_game();
    void resume_game();

    void update_scorebox(int level, int score);
    void update_hsbox(char *str);

    BillDrawing(int X,int Y,int W,int H,const char *l=0) :
		    Fl_Double_Window(X,Y,W,H,l){playing=0; timer=0; box(FL_DOWN_BOX);}
    void draw();
    int handle(int e);
};

extern BillDrawing *field;

#endif

