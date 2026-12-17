#include "objects.h"
#include "x11.h"
#include "Strings.h"

#include <efltk/Fl_Pixmap.h>
#include <efltk/Fl_Image.h>
#include <efltk/Fl_Locale.h>

#ifdef __GNUC__
#include <stdarg.h>
#endif

void cb(Fl_Widget*o,void*p)
{
	((Fl_Window*)p)->hide();
}


void cb_newgame(Fl_Widget*o,void*)
{
	field->timer=0;
	if(!fl_ask(_("Start new game?")))
	{
		field->timer=1;
		return;
	}
	game.start(1);
}


void cb_pause(Fl_Widget*o,void*)
{
	if(game.get_state()==game.PLAYING)
	{
		field->timer=0;
		fl_message(_("Game paused.  Press Ok to continue."));
	}
	field->timer=1;
}


void cb_level(Fl_Widget*o,void*p)
{
	char* r;int i;
	if((r=(char*)fl_input(_("Warp to level"), "1",game.level))!=NULL)
	{
		if((i=atoi(r))>0)
		{
			game.setup_level(i);
			game.start(game.level);
		}
	}
}


void cb_highscore(Fl_Widget*o,void*)
{
	field->timer=0;
	fl_message(field->hscore);
	field->timer=1;
}


void cb_quit(Fl_Widget*o,void*)
{
	field->timer=0;
	if(fl_ask(_("Quit?"))==1)game.quit();
	field->timer=1;
}


void cb_story(Fl_Widget*o,void*)
{
	field->timer=0;
	Fl_Window wabout(game.logo.width+50, game.logo.height+300, _("Story"));
	Fl_Box bx_about(25,0,game.logo.width,game.logo.height);
	bx_about.box(FL_FLAT_BOX);
	//game.logo.pix->label(&bx_about);
	bx_about.image(game.logo.pix);
	Fl_Box bx_about2(0,game.logo.height,wabout.w(),275, storystr);
	bx_about2.box(FL_FLAT_BOX);
	bx_about2.label_size(12);
	bx_about2.align(FL_ALIGN_WRAP|FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

	Fl_Return_Button but_ok((wabout.w()-50)/2,game.logo.height+277,50,23, _("OK"));
	but_ok.callback(cb,&wabout);
	
	wabout.set_modal();
	wabout.show();
	while (wabout.shown()) Fl::check();
	field->timer=1;
}


void cb_rules(Fl_Widget*o,void*)
{
	field->timer=0;
	Fl_Window wabout(game.logo.width+50,game.logo.height+300, _("Rules"));
	
	Fl_Box bx_about(25,0,game.logo.width,game.logo.height);
	bx_about.box(FL_FLAT_BOX);
	//game.logo.pix->label(&bx_about);
	bx_about.image(game.logo.pix);
	Fl_Box bx_about2(0,game.logo.height,wabout.w(),275,rulesstr);
	bx_about2.box(FL_FLAT_BOX);

	bx_about2.label_size(12);
	bx_about2.align(FL_ALIGN_WRAP|FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	
	Fl_Return_Button but_ok((wabout.w()-50)/2,game.logo.height+277,50,23, _("OK"));
	but_ok.callback(cb,&wabout);
	
	wabout.set_modal();
	wabout.show();
	while (wabout.shown()) Fl::check();
	field->timer=1;
}


void cb_about(Fl_Widget*o,void*)
{
	field->timer=0;
	Fl_Window wabout(200, 180, _("About"));

	Fl_Box bx_about(5, 10, 190, 53, "The eXBill classic game");
	bx_about.box(FL_FLAT_BOX);
	bx_about.label_size(19);
	bx_about.align(FL_ALIGN_WRAP|FL_ALIGN_CENTER);

	Fl_Box bx_about2(5, 70, 190, 75, "FLTK Port by Yury Fedorchenko 2001, FLTK2&EDE port by Martin Pekar, based on classic xbill game Copyright (c) 1994-6 Psychosoft.");
	bx_about2.box(FL_FLAT_BOX);
	bx_about2.label_size(12);
	bx_about2.align(FL_ALIGN_WRAP|FL_ALIGN_CENTER);

	Fl_Return_Button but_ok(80, 150, 50, 23, _("OK"));
	but_ok.callback(cb, &wabout);
	
	wabout.set_modal();
	wabout.show();
	while(wabout.shown()) Fl::check();
	field->timer=1;
}


void timer_eh(void* client_data)
{
	if (field->timer) game.update();
	Fl::repeat_timeout(0.25,timer_eh);
}
