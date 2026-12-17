#include <efltk/Fl.h>
#include <efltk/Fl_Window.h>
#include <efltk/Fl_Box.h>
#include <efltk/Fl_Input.h>
#include <efltk/Fl_Button.h>

#include "Board.h"

Fl_Window *win;
Board * board;
Fl_Input * score;

static void make_window()
{
    win = new Fl_Window(640, 400, "eColourKiller"); {    
		board = new Board(0, 0, FL_ALIGN_CLIENT);
        
		Fl_Group *gright = new Fl_Group(0, 100, FL_ALIGN_RIGHT); {
			gright->layout_spacing(5);
            
			Fl_Button *bnew = new Fl_Button(5,5,90,20, "New game");
            bnew->connect(FL_VALUE_CHANGED, SLOT(board, new_game));
            
			Fl_Button *bexit = new Fl_Button(5,30,90,20, "Exit");
            bexit->connect(FL_VALUE_CHANGED, SLOT(board, exit_game));
			
            score = new Fl_Input(5,60+15,90,20, "Score:");
			score->readonly(1);
			score->button_color(score->color()); //"hide" cursor
            score->align(FL_ALIGN_TOP);

			Fl_Input *sel = new Fl_Input(5, 400-25, 90, 20, "Selected:");
			sel->text_size(10);
			sel->readonly(1);
			sel->button_color(score->color()); //"hide" cursor
            sel->align(FL_ALIGN_TOP | FL_ALIGN_LEFT);
			sel->layout_align(FL_ALIGN_BOTTOM);
            
			board->connect(Board::SCORE_CHANGED,	SLOT(score, slot_value));
			board->connect(Board::SELECTED_CHANGED,	SLOT(sel, slot_value));
		} gright->end();	
	} win->end();

	win->size_range(240, 150);
	win->resizable(win);
}

int main(int argc, char * argv[])
{
    make_window();
    win->show();
    return Fl::run();
}

