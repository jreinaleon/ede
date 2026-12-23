/*
 *
 * EDE Browser class
 * Part of edelib.
 * Copyright (c) 2005-2007 EDE Authors.
 *
 * This program is licenced under terms of the 
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */


#include "EDE_Browser.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <algorithm>

#include <FL/Fl.H>
#include <FL/Fl_Window.H>



// ---------------- SORT ----------------


// convert size string to float - used for sorting files by size
static double sizetof(const std::string& s) {
	double d=atof(s.c_str());
	if (s.find_first_of("gG") != std::string::npos)
		d*=1024*1024*1024;
	else if (s.find_first_of("mM") != std::string::npos)
		d*=1024*1024;
	else if (s.find_first_of("kK") != std::string::npos)
		d*=1024;
	return d;
}

// Sort function - return true if first is larger then second, otherwise false
bool EDE_Browser::sortfn(const std::string& s1, const std::string& s2, SortType type) {
	switch(type) {
	  case ALPHA_SORT:
		return s1>s2;
	  case ALPHA_CASE_SORT:
		return (strcasecmp(s1.c_str(),s2.c_str())>0);
	  case NUMERIC_SORT:
		return (atof(s1.c_str())>atof(s2.c_str()));
	  case DATE_SORT:
		// unimplemented
		// TODO: use edelib::Date
		return false;
	  case FILE_SIZE_SORT:
		return (sizetof(s1)>sizetof(s2));
	  default:
		return false; // NO_SORT
	}
}


// Optimized quick sort algorithm 
void EDE_Browser::mqsort(std::vector<std::string>& arr, int beg, int end, SortType type) {
	bool k = sort_direction ? false : true;
	if (end > beg + 1)
	{
		const std::string piv = arr[beg]; int l = beg + 1, r = end;
		while (l < r)
		{
			if (k^sortfn(arr[l],piv,type)) // ^ is XOR
				l++;
			else if (l==r-1)  // avoid costly swap if they're the same
				r--;
			else {
				swap(--r,l); // Fl_Browser::swap()
				std::swap(arr[l], arr[r]); // update array
			}
		}
		// avoid costly swap if they're the same
		if (beg==l-1) 
			l--;
		else {
			swap(--l,beg);
			std::swap(arr[beg], arr[l]); // update array
		}

		// recursion
		mqsort(arr, beg, l, type);
		mqsort(arr, r, end, type);
	}
}



// callback for header buttons
void header_callback(Fl_Widget*w, void*) {
	Fl_Group* heading = (Fl_Group*)w->parent();
	EDE_Browser* browser = (EDE_Browser*)w->parent()->parent();
	for (int i=heading->children(); i--; )
		if (w == heading->child(i)) { browser->sort(i); break; }
}

// Toggle-type method
void EDE_Browser::sort(int column) {
	SortType t = column_sort_types_[column];
	if (t==NO_SORT) t=ALPHA_SORT;
	if (column!=sort_column || sort_type==NO_SORT)
		sort(column, t, false);
	else
		sort(column, sort_type, !sort_direction);
}

// Real sorting method with three parameters
#define SYMLEN 6

// Where column n of a delimited line ends; npos if the line has fewer columns
static std::string::size_type column_end(const std::string& line, int column, char delim) {
	std::string::size_type start = 0;
	for (int col=0; ; col++) {
		const auto end = line.find(delim, start);
		if (col==column) return end==std::string::npos ? line.size() : end;
		if (end==std::string::npos) return std::string::npos;
		start = end+1;
	}
}

void EDE_Browser::sort(int column, SortType type, bool reverse) {
	const char colchar = Fl_Icon_Browser::column_char();

	// FIXME sort() shouldn't call column_header() because that calls show_header() and that
	// deletes all buttons from header (so they could be recreated). This cause valgrind errors
	// since sort is called in button callback - you can't delete a widget in its own callback

	std::string header = column_header_;

	// Remove old sort direction symbol (if any) from header
	if (sort_type != NO_SORT) {
		const auto end = column_end(header, sort_column, colchar);
		if (end != std::string::npos && end >= SYMLEN-1)
			header.erase(end-(SYMLEN-1), SYMLEN-1);
	}

	// Add new symbol
	if (type != NO_SORT) {
		const auto end = column_end(header, column, colchar);
		if (end != std::string::npos)
			header.insert(end, reverse ? "@-22<" : "@-22>");
	}
	column_header(header.c_str());
	sort_column=column; sort_type=type; sort_direction=reverse;

	// Start actually sorting
	if (type != NO_SORT) {
		// First create an array of strings in a given column
		std::vector<std::string> sorttext(size()+1); // index starts from 1 for simplicity in mqsort
		for (int i=1;i<=size();i++) {
			const std::string line = text(i);
			// the column, or the last one if the line has fewer
			std::string::size_type start = 0;
			for (int col=0; col<column; col++) {
				const auto next = line.find(colchar, start);
				if (next==std::string::npos) break;
				start = next+1;
			}
			const auto end = line.find(colchar, start);
			sorttext[i] = line.substr(start, end==std::string::npos ? end : end-start);
		}

		mqsort(sorttext, 1, size()+1, type);
		redraw();
	}
}


// --------------------------------------


static void scroll_cb(Fl_Widget* w, void*) {
	Fl_Scrollbar *s = (Fl_Scrollbar*)w;
	EDE_Browser *b = (EDE_Browser*)w->parent();
	b->hposition(s->value());
}


// ctor
EDE_Browser::EDE_Browser(int X,int Y,int W,int H,const char *L) : Fl_Icon_Browser(X,Y,W,H),
	  totalwidth_(0), has_header_(false), sort_column(0), sort_type(NO_SORT), sort_direction(false) {

	thegroup = new Fl_Group(X,Y,W,H);
	thegroup->begin();
		heading = new Heading(0,0,W,buttonheight);
 		heading->box(FL_FLAT_BOX); // draw heading background
		heading->align(FL_ALIGN_CLIP);
		heading->end();
		heading->hide();
		heading->parent(this); // for callback
	
		hscrollbar = new Fl_Scrollbar(1, H-Fl::scrollbar_size(), W-Fl::scrollbar_size()-3, Fl::scrollbar_size()); // take account for edges
		hscrollbar->type(FL_HORIZONTAL);
		hscrollbar->hide();
		hscrollbar->parent(this); // for callback
		hscrollbar->callback(scroll_cb);
	thegroup->end();
	thegroup->add(this);

	has_scrollbar(VERTICAL);

	resizable(0);
	thegroup->resizable(this);
	thegroup->align(FL_ALIGN_CLIP);

	// EDE_Browser is always a multiple-selection browser 
	type(FL_MULTI_BROWSER);

	column_sort_types_.fill(NO_SORT);
}


// Deallocate all memory used by header labels
void EDE_Browser::cleanup_header() {
	// Deallocate old button labels
	heading->clear();
}

//make buttons invisible
void EDE_Browser::hide_header() {
	if (heading->visible()) resize(x(),y()-buttonheight,w(),h()+buttonheight);
	cleanup_header();
	heading->hide();
}

// Regenerate and display header
void EDE_Browser::show_header() {
	int button_x=0;
	std::string::size_type start = 0;
	const int* l = Fl_Icon_Browser::column_widths();
	cleanup_header();
	for (int i=0; i==0||l[i-1]; i++) {
		// If the button is last, calculate size
		int button_w = l[i];
		if (button_w == 0) button_w = totalwidth_-button_x;

		// Get part of header until delimiter char
		const auto delim = column_header_.find(Fl_Icon_Browser::column_char(), start);
		Fl_Button *b = new Fl_Button(button_x,heading->y(),button_w,buttonheight);
		b->copy_label(column_header_.substr(start, delim==std::string::npos ? delim : delim-start).c_str());

		b->align(FL_ALIGN_INSIDE|FL_ALIGN_LEFT|FL_ALIGN_CLIP);
		b->callback(header_callback);
		b->labelsize(12); // FIXME: hack for label size
		//b->labelcolor(FL_DARK3);
		heading->add(b);
		button_x += l[i];

		if (delim != std::string::npos)
			start=delim+1; // next field
	}
	if (!heading->visible()) resize(x(),y()+buttonheight,w(),h()-buttonheight);
	heading->resizable(0); // We will resize the heading and individual buttons manually
	heading->show();
	heading->redraw(); //in case it was already visible
}

// Subclassed to resize heading and browser if neccessary
void EDE_Browser::column_widths(const int* l) {
	totalwidth_=0;
	int i; 
	for (i=0; l[i]; i++) totalwidth_+=l[i];
//	if (total>=scroll->w()) {
//		Fl_Icon_Browser::size(total,h());
//	}
	// If there was heading before, regenerate
	if (heading->visible())
		heading->size(totalwidth_,buttonheight);
//		show_header();

	// Second array for the Fl_Browser
	std::vector<int> widths(l, l+std::max(i-1,0));
	widths.push_back(0);
	// l may point into browser_widths_, so it is replaced only now
	browser_widths_.swap(widths);
	Fl_Icon_Browser::column_widths(browser_widths_.data());

	// Redraw parent so we don't get ugly artifacts after shrinking last button
	// Doesn't work anymore!
//	parent()->redraw();
}

const int* EDE_Browser::column_widths() const {
	int i,total=0;
	const int *l=Fl_Icon_Browser::column_widths();
	for (i=0; l[i]; i++) total+=l[i];

	all_widths_.assign(l, l+i);
	all_widths_.push_back(totalwidth_-total);
	all_widths_.push_back(0);
	return all_widths_.data();
}


// Subclassed handle() for keyboard searching
int EDE_Browser::handle(int e) {
	if (e==FL_FOCUS) { fprintf(stderr, "EB::focus\n"); }
	if (e==FL_KEYBOARD && Fl::event_state()==0) {
		// when user presses a key, jump to row starting with that character
		int k=Fl::event_key();
		if ((k>='a'&&k<='z') || (k>='A'&&k<='Z') || (k>='0'&&k<='9')) {
			if (k>='A'&&k<='Z') k+=('a'-'A');
			int ku = k - ('a'-'A'); //upper case
			int p=lineno(selection());
			for (int i=1; i<=size(); i++) {
				int mi = (i+p-1)%size() + 1; // search from currently selected one
				if (text(mi)[0]==k || text(mi)[0]==ku) {
					// select(line,0) just moves focus to line without selecting
					// if line was already selected, it won't be anymore
					select(mi,selected(mi));
					middleline(mi);
					//break;
					return 1; // menu will get triggered on key press :(
				}
			}
		}
		// Attempt to fix erratic behavior on enter key
		// Fl_Browser seems to do the following on enter key:
		// - when item is both selected and focused, callback isn't called at all (even FL_WHEN_ENTER_KEY_ALWAYS)
		// - when no item is selected, callback is called 2 times on focused item
		// - when one item is selected and other is focused, callback is first called on selected then on
		//   focused item, then the focused becomes selected
		// This partial fix at least ensures that callback is always called. Callback function should
		// deal with being called many times repeatedly.
		if ((when() & FL_WHEN_ENTER_KEY_ALWAYS) && k == FL_Enter) {
//			if (changed()!=0) {
				//fprintf(stderr,"do_callback()\n"); 
				do_callback();
//			}
		}

		if (k == FL_Tab) {
fprintf (stderr, "TAB\n");
			
//			Fl_Icon_Browser::handle(FL_UNFOCUS); return 1;
		}
	}
	return Fl_Icon_Browser::handle(e);
}

// Overload resize for show/hide horizontal scrollbar
void EDE_Browser::resize(int X, int Y, int W, int H) {
	int fsbs = Fl::scrollbar_size();
	if (W >= totalwidth_) {
		// hide scrollbar
		if (hscrollbar->visible())
			hscrollbar->hide();
		H += fsbs;
	} else {
		// show scrollbar
		hscrollbar->value(hscrollbar->value(), W, 0, totalwidth_);
		if (!hscrollbar->visible()) {
			hscrollbar->resize(X+1, Y+H-fsbs, W-fsbs-3, fsbs);
			hscrollbar->show();
			H -= fsbs;
		} else {
			hscrollbar->resize(X+1, Y+H, W-fsbs-3, fsbs);
			hscrollbar->redraw();
		}
	}

	heading->resize(X, Y-buttonheight, W, buttonheight);
//	else
//		heading->position(X, Y);
	Fl_Icon_Browser::resize(X,Y,W,H);
}




// *****************
// class Heading - implementation
// *****************

// The following code is modified from Fl_Tile.cxx and extensively commented, as I was trying
// to figure it out ;)

static void set_cursor(Fl_Group*t, Fl_Cursor c) {
	static Fl_Cursor cursor;
	if (cursor == c || !t->window()) return;
	cursor = c;
#ifdef __sgi
	t->window()->cursor(c,FL_RED,FL_WHITE);
#else
	t->window()->cursor(c);
#endif
}

static Fl_Cursor cursors[4] = {
	FL_CURSOR_DEFAULT,
	FL_CURSOR_WE,
	FL_CURSOR_NS,
	FL_CURSOR_MOVE
};

int EDE_Browser::Heading::handle(int event) {

	static int sdrag; // Type of drag
	static int sdx; // Event distance from the widget boundary
	static int sx; // Original event x
#define DRAGH 1
#define DRAGV 2
               
// width of grabbing area in pixels:
#define GRABAREA 4

	// Event coordinates
	int evx = Fl::event_x();
	int evy = Fl::event_y();

	if (event==FL_FOCUS) return 0; // this is a focusless widget!	
// 	if (event==FL_FOCUS && Fl::event_key()==FL_Tab) {
// 		parent()->take_focus(); // heading shouldn't take focus
// 		return 1;
// 	}

	switch (event) {

		case FL_MOVE:
		case FL_ENTER:
		case FL_PUSH: {
			int mindx = 100;
//			int mindy = 100;
//			int oldx = 0;
//			int oldy = 0;
			
			Fl_Widget*const* a = array();
			
			// Is there a button boundary within GRABAREA ?
			for (int i=0; i<children(); i++) {
				Fl_Widget* o = *a++;
				if (o == resizable()) continue; // resizable has a special meaning in Fl_Tile, but we don't use it in Heading
				if (o->y()<=evy+GRABAREA && o->y()+o->h()>=evy-GRABAREA) {
					int t = evx - (o->x()+o->w());
					if (abs(t) < mindx) {
						sdx = t;
						mindx = abs(t);
					}
				}
			}
			
			sdrag = 0; sx = 0;
			if (mindx <= GRABAREA) {sdrag = DRAGH; sx = evx;}
			set_cursor(this, cursors[sdrag]);
			if (sdrag) return 1;
			return Fl_Group::handle(event);
		}

		case FL_LEAVE:
			set_cursor(this, FL_CURSOR_DEFAULT);
			break;

		case FL_DRAG:
			// This is necessary if CONSOLIDATE_MOTION in Fl_x.cxx is turned off:
			// if (damage()) return 1; // don't fall behind
		case FL_RELEASE: {
			if (!sdrag) return 0; // should not happen
			Fl_Widget* r = resizable(); if (!r) r = this;
			
			// Calculate where the new boundary (newx) should be 
			int newx = 0; 
			if (sdrag&DRAGH) {
				newx = Fl::event_x()-sdx;
				if (newx < r->x()) newx = r->x();
				else if (newx > r->x()+r->w()) newx = r->x()+r->w();
			}
			
			// Mouse movement distance (dx)
			int dx = Fl::event_x()-sx;
			
			Fl_Widget*const* a = array();
			
			// Here we check if any widget will get size 0 
			// because column size 0 is illegal in Browser
			for (int i=children(); i--; ) {
				Fl_Widget* o = a[i];
				int end = o->x()+o->w(); // End coord. of widget
				if ((end == newx-dx || newx<1) && o->w()+dx < 1) {
					set_changed();
					do_callback();
					set_cursor(this, FL_CURSOR_DEFAULT);
					return 1;
				}
			}

			if (newx>=w()) newx+=dx; // last button is resized by dragging the edge
			
			// Go again through list of widgets and resize everything
			std::vector<int> columns(children()+1);
			int j=0;
			for (int i=children(); i--; ) {
				Fl_Widget* o = *a++;
				int end = o->x()+o->w(); // End coord. of widget
				
				if (end == newx-dx) { 
					// Resize left widget
					o->damage_resize(   o->x(), o->y(), o->w()+dx, o->h());
				} else if (end > newx-dx) { 
					// Resize all remaining widgets to the right
					o->damage_resize(o->x()+dx, o->y(), o->w(), o->h());
				}
				// Push new width into the columns array
				columns[j++]=o->w();
			}
			columns[j]=0;

			// This is the EDE_Browser method. It will also resize the heading and
			// the browser if neccessary
			EDE_Browser*b = (EDE_Browser*)parent(); 
			b->column_widths(columns.data());
			b->redraw(); // OPTIMIZE (some smart damage in column_widths() ?)
			
			// There will be many RELEASE events, so we update sx (used when calculating dx)
			sx=Fl::event_x();
			
			if (event == FL_DRAG) set_changed();
			do_callback();
			return 1;
		}
	}

	return Fl_Group::handle(event);
}
