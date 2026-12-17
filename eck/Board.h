#ifndef __BOARD_H__
#define __BOARD_H__

#include <efltk/Fl_Widget.h>

#define clear_bit(byte, bit)	(byte) &= ~(bit)
#define set_bit(byte, bit)		(byte) |= (bit)
#define isset_bit(byte, bit)	(((byte) & (bit))==(bit))

class Board : public Fl_Widget
{
    protected:
		enum {
			CLEAN		= 0,
			DIRTY		= (1<<2),
			SELECTED	= (1<<3),
		};

        int nrw_, nrh_, nr_;
        int * table_[2];
        int nrcol_;
        int score_;

        void nr(int w, int h);
        void nrcol(int v);
        void score(int v);
        int nr2score(int n);
        int add_score(int dv);
        
		int &col_at(int x, int y)	{ return table_[0][nrw_*y+x]; }
		int &col_at(int idx)		{ return table_[0][idx]; }

		int &flags_at(int x, int y)	{ return table_[1][nrw_*y+x]; }
		int &flags_at(int idx)		{ return table_[1][idx]; }

        int select_rec(int x, int y, bool sel);
        void select_at(int x, int y, bool sel);

        int delete_rec(int x, int y);
        void delete_at(int x, int y);

		bool is_dirty(int x, int y) const { return isset_bit(table_[1][nrw_*y+x], DIRTY); }
		bool is_dirty(int idx) const { return isset_bit(table_[1][idx], DIRTY); }

		int index_at(int x, int y) const { return (nrw_*y+x); }

        void pack();
        int has_neighbour(int x, int y);
        int check_end();
        
		void draw_bg();
        void draw();
        int handle(int event);
    public:
		// Events
        enum {
            SCORE_CHANGED		= 32,
			SELECTED_CHANGED	= 33
        };

        Board(const char * label, int layout_width, Fl_Align layout_align);
        ~Board();

        DEFSLOT(Fl_Widget, Board, new_game);
        DEFSLOT(Fl_Widget, Board, exit_game);

        void new_game();
        void exit_game();
};
#endif
