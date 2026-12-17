#include  "Board.h"

#include <stdlib.h>
#include <efltk/Fl.h>
#include <efltk/Fl_Image.h>
#include <efltk/Fl_Window.h>
#include <efltk/fl_draw.h>
#include <efltk/fl_ask.h>

static Fl_Color colors[] = {
	FL_NO_COLOR,
	FL_RED,
	fl_darker(FL_GREEN),
	FL_BLUE,
	FL_MAGENTA,
	FL_CYAN,
	FL_DARK3
};

void Board::nr(int w, int h)
{
    nrw_ = w; nrh_ = h; nr_ = w*h;
    if (table_[0]) free(table_[0]);
    if (table_[1]) free(table_[1]);
    table_[0] = (int*)malloc(sizeof(int)*nr_);
    table_[1] = (int*)malloc(sizeof(int)*nr_);
}

void Board::nrcol(int v)
{
    nrcol_ = v;
}

void Board::score(int v)
{
    static char buff[32];
    score_ = v;
    sprintf(buff, "%d", score_);
    emit_signal(SCORE_CHANGED, (void*) buff);
}

int Board::nr2score(int n)
{
    return (n-1)*(n-2)/2;
}

int Board::add_score(int dv)
{
    score(score_ + dv);
	return 0;
}
        
void Board::draw_bg()
{
	if(image()) {
		draw_frame();
		draw_inside_label();
	} else {
		draw_box();
	}
}

void Board::draw()
{
    if (nr_ == 0) { 
		Fl_Widget::draw();
		return;
	}

	int X=0, Y=0, W=w(), H=h();
	box()->inset(X,Y,W,H);

    int cw = W / nrw_;
    int ch = H / nrh_;
    int tw = cw * nrw_;
    int th = ch * nrh_;
    int x, y;	

	X += (W-tw)/2;
	Y += (H-th)/2;

	if(damage() & FL_DAMAGE_ALL) {
		if(!button_box()->fills_rectangle())
			draw_bg();
		else {
			fl_push_clip(0,0,w(),h());
			fl_clip_out(X, Y, tw, th);
			draw_bg();
			fl_pop_clip();
		}
	}

    for(x = 0; x < nrw_; x++) {
        for(y = 0; y < nrh_; y++) {
		
			int idx = index_at(x, y);			

			if(damage() & FL_DAMAGE_ALL) {
				int col = col_at(idx);
				if(col) {
					if(isset_bit(flags_at(idx), SELECTED)) 
						col = fl_color_average(col, FL_WHITE, .5f);;
			        button_box()->draw(x*cw+X, y*ch+Y, cw, ch, col);
				} else {
					if(button_box()->fills_rectangle()) {
						if(image()) {
							fl_push_clip(x*cw+X, y*ch+Y, cw, ch);
							draw_bg();
							fl_pop_clip();
						} else {
							fl_rectf(x*cw+X, y*ch+Y, cw, ch, color());
						}
					}
				}
			} else if(is_dirty(idx)) {
	            int col = col_at(idx);
				if (col) {
					if(!button_box()->fills_rectangle()) {
						if(image()) {
							fl_push_clip(x*cw+X, y*ch+Y, cw, ch);
							draw_bg();
							fl_pop_clip();
						} else {
							fl_rectf(x*cw+X, y*ch+Y, cw, ch, color());
						}
					}
					if(isset_bit(flags_at(idx), SELECTED)) 
						col = fl_color_average(col, FL_WHITE, .5f);;
			        button_box()->draw(x*cw+X, y*ch+Y, cw, ch, col);
				} else {					
					if(image()) {
						fl_push_clip(x*cw+X, y*ch+Y, cw, ch);
						draw_bg();
						fl_pop_clip();
					} else {
						fl_rectf(x*cw+X, y*ch+Y, cw, ch, color());
					}
				}
			}
			clear_bit(flags_at(idx), DIRTY);
        }
	}
}

int Board::handle(int event)
{
	static int clicked_x = -1, clicked_y = -1;
	static int last_x = -1, last_y = -1; 
	static int last_col = -1;

	int X=0, Y=0, W=w(), H=h();
	box()->inset(X,Y,W,H);

	int cw = W / nrw_;
	int ch = H / nrh_;
	int x = Fl::event_x() / cw;
	int y = Fl::event_y() / ch;

    switch (event) {
	case FL_PUSH:
        clicked_x = x;
        clicked_y = y;
        return 1;

	case FL_RELEASE:
		// Check if we released mouse on same slot
		if(clicked_x != x && clicked_y != y) 
			break;
			
		delete_at(x, y);	
		last_x=-1; last_y=-1;
		// Fall throught - select new items as needed

	case FL_MOVE:
		if(last_x != x || last_y != y) {
			if(last_col == col_at(x, y)) return 1;
			if(last_x>0 && last_y>0)
				select_at(last_x, last_y, false);
			last_x = x; 
			last_y = y;
			last_col = col_at(x, y);
			select_at(x, y, true);
		}		
		return 1;

	default:
		break;
    }
    return Fl_Widget::handle(event);
}

Board::Board(const char * label, int layout_width, Fl_AlignEnum layout_align)
    :Fl_Widget(label, layout_width, layout_align),
     nr_(0), nrcol_(3)
{
	table_[0] = 0;
	table_[1] = 0;

    nr(10, 10);
    new_game();

	box(FL_DOWN_BOX);
	button_box(FL_UP_BOX);
	//button_box(FL_ROUND_UP_BOX);

#ifdef _WIN32
	Fl_Image *i = Fl_Image::read("./images/desktop.gif");
#else
	Fl_Image *i = Fl_Image::read(PREFIX"/share/ede/apps/eck/desktop.gif");
#endif	
	if(i) {			
		image(i);
		//align(FL_ALIGN_INSIDE|FL_ALIGN_SCALE);
		align(FL_ALIGN_INSIDE|FL_ALIGN_TILED);
	}
}

Board::~Board()
{
    if (table_) free(table_);
	if(image()) {
		Fl_Image *i = image();
		delete i;
	}
}

void Board::new_game()
{
    int x,y;
    score(0);
    for(x = 0; x < nrw_; x++)
        for(y = 0; y < nrh_; y++){
			int idx = index_at(x,y);
            col_at(idx) = colors[1 + (rand() % nrcol_)];
			flags_at(idx) = DIRTY;
        }
    redraw();
}

void Board::exit_game()
{
    window()->hide();
}

int Board::delete_rec(int x, int y)
{
    int cnt = 1;
    int col = col_at(x, y);
    col_at(x,y) = 0;
    if (x > 0       && col_at(x-1, y) == col) cnt+=delete_rec(x-1, y);
    if (x < nrw_-1  && col_at(x+1, y) == col) cnt+=delete_rec(x+1, y);
    if (y > 0       && col_at(x, y-1) == col) cnt+=delete_rec(x, y-1);
    if (y < nrh_-1  && col_at(x, y+1) == col) cnt+=delete_rec(x, y+1);
    return cnt;
}

void Board::delete_at(int x, int y)
{
    if (x < 0 || x >= nrw_) return;
    if (y < 0 || y >= nrh_) return;
    if (!has_neighbour(x, y)) return;
    int cnt = delete_rec(x, y);
    pack();
    add_score(nr2score(cnt));
}

int Board::select_rec(int x, int y, bool sel)
{
    int cnt = 1;
    int idx = index_at(x, y);

    int col = col_at(idx); 
	if(sel) {
		set_bit(flags_at(idx), SELECTED);		
		if (x > 0       && col_at(x-1, y) == col && !isset_bit(flags_at(x-1, y), SELECTED)) cnt+=select_rec(x-1, y, sel);
		if (x < nrw_-1  && col_at(x+1, y) == col && !isset_bit(flags_at(x+1, y), SELECTED)) cnt+=select_rec(x+1, y, sel);
		if (y > 0       && col_at(x, y-1) == col && !isset_bit(flags_at(x, y-1), SELECTED)) cnt+=select_rec(x, y-1, sel);
		if (y < nrh_-1  && col_at(x, y+1) == col && !isset_bit(flags_at(x, y+1), SELECTED)) cnt+=select_rec(x, y+1, sel);
	} else {
		clear_bit(flags_at(idx), SELECTED);		
		if (x > 0       && col_at(x-1, y) == col && isset_bit(flags_at(x-1, y), SELECTED)) cnt+=select_rec(x-1, y, sel);
		if (x < nrw_-1  && col_at(x+1, y) == col && isset_bit(flags_at(x+1, y), SELECTED)) cnt+=select_rec(x+1, y, sel);
		if (y > 0       && col_at(x, y-1) == col && isset_bit(flags_at(x, y-1), SELECTED)) cnt+=select_rec(x, y-1, sel);
		if (y < nrh_-1  && col_at(x, y+1) == col && isset_bit(flags_at(x, y+1), SELECTED)) cnt+=select_rec(x, y+1, sel);
	}
	set_bit(flags_at(idx), DIRTY);
    return cnt;
}

void Board::select_at(int x, int y, bool sel)
{
	int cnt=0;
    if (x < 0 || x >= nrw_) cnt = 0;
    else if (y < 0 || y >= nrh_) cnt = 0;
    else if (!has_neighbour(x, y)) cnt = 0;
	else {
		cnt = select_rec(x, y, sel);
		redraw(FL_DAMAGE_VALUE);
	}

	static char buff[32];    
    sprintf(buff, "%d", cnt);
    emit_signal(SELECTED_CHANGED, (void*) buff);
}

void Board::pack()
{
    // pack columns
    int x, y, s, d;
    int nrs[100];
    for(x = 0; x < nrw_; x++){
        nrs[x] = 0;
        s = nrh_-1;
        d = s;
        while (s >= 0){
            if (col_at(x, s) == 0) { s--; continue; }
            nrs[x] ++;
            if (s != d) { 
				col_at(x, d) = col_at(x, s); 
				flags_at(x, d) = DIRTY;
			}
            s--; d--;
        }
        while (d >= 0){
            col_at(x, d) = 0;	
			flags_at(x, d) = DIRTY;
            d--;
        }
    }
    // pack rows
    s = 0;
    d = 0;
    while (s < nrw_) {
        if (nrs[s] == 0) { s++; continue; }
        if (s != d) {
            for(y = 0; y < nrh_; y++) {
                col_at(d, y) = col_at(s, y);
				flags_at(d, y) = DIRTY;
			}
        }
        s++; d++;
    }
    while (d < nrw_) {
        for(y = 0; y < nrh_; y++) {
            col_at(d, y) = 0;
			flags_at(d, y) = DIRTY;
		}
        d++;
    }
    
	redraw(FL_DAMAGE_VALUE);
    check_end();
}

int Board::has_neighbour(int x, int y)
{
    int col = col_at(x, y);
    if (col == 0) return 0;
    int cnt = 0;
    if (x > 0 && col_at(x-1, y) == col) cnt++; else
    if (x < nrw_-1 && col_at(x+1, y) == col) cnt++; else
    if (y > 0 && col_at(x, y-1) == col) cnt++; else
    if (y < nrh_-1 && col_at(x, y+1) == col) cnt++;
    return cnt;
}

int Board::check_end()
{
    int x, y;
    int flag = 0;
    for(x = 0; x < nrw_; x++){
        for(y = 0; y < nrh_; y++){
            if (has_neighbour(x, y)){
                flag++;
                break;
            }
            if (flag) break;
        }
    }
    if (!flag){
        fl_alert("Game over!\nYour score is %d", score_);
        new_game();
    }
    return flag;
}


