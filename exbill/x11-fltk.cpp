#include "objects.h"
#include "x11.h"

void BillDrawing::update_hsbox(char *str)
{
	strcpy(hscore,str);
}


void BillDrawing::update_scorebox(int level, int score)
{
	char str[40];
	snprintf(str, 40, _("After Level %d:\nYour score: %d"), level, score);
	fl_message(str);
}


void BillDrawing::draw()
{
	static char str[80];
	fl_color(FL_WHITE);
	Fl_Flags flags = this->flags();
	box()->draw(0, 0, w(), h(), FL_WHITE/*color()*/, flags/*|FL_INVISIBLE*/);
	switch(game.get_state())
	{
		case game.PLAYING:
			net.draw();
			bill.draw();
			bucket.draw();
			snprintf(str, sizeof(str)-1, _("Bill:%d/%d  System:%d/%d/%d  Level:%d  Score:%d"),
				bill.on_screen, bill.off_screen, net.base, net.off,net.win, game.level, game.score);
			fl_color(FL_BLUE);
			fl_draw(str,3,h()-12);
			break;
		case game.END:
			net.draw();
			break;
		case game.BETWEEN:
			break;
		case 4:
			game.logo.draw_centred(w()/2,h()/2);
			break;
	}
}


int BillDrawing::handle(int e)
{
	switch(e)
	{
		case FL_LEAVE:
			if(!Fl::event_inside(x(), y(), w(), h()))timer = 0;
			return 0;
		case FL_ENTER:
			if(game.get_state()==game.PLAYING&&timer==0)timer=1;
			return 1;
		case FL_PUSH:
			game.button_press(Fl::event_x(),Fl::event_y());
			return 1;
		case FL_RELEASE:
			return game.button_release(Fl::event_x(),Fl::event_y());
		case FL_DRAG:
			redraw();
			return 1;
	}
	return Fl_Double_Window::handle(e);
}
