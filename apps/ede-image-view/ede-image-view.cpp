// SPDX-FileCopyrightText: 2006-2007 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * ede-image-view, EDE image viewer
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2006-2007 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
#include <edelib/Nls.h>
#include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>
#include <string>

#include <FL/Fl.H>
#include <FL/platform.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>
#include <FL/filename.H>
#include <edelib/Ede.h>
#include <edelib/ImageOps.h>
#include <edelib/ToolBar.h>

#define DEBUG 1

// Supported image types
const char* supported[] = {"bm","bmp","gif","jpg","pbm","pgm","png","ppm","xbm","xpm",0};

// Global variables used everywhere
std::string filename, directory;

// an environment variable, empty when it is not set
static const char *env(const char *name) {
	const char *value = getenv(name);
	return value ? value : "";
}
Fl_Double_Window* w;
float zoomfactor;
bool autozoom=false;
// The picture being viewed: the pixels of the file plus the edits made so far (rotate, flip,
// crop). "shown" is the same picture scaled to the zoom; the box of the scroll draws it.
std::unique_ptr<Fl_RGB_Image> pic;
std::unique_ptr<Fl_Image> shown;
std::vector<std::unique_ptr<Fl_RGB_Image>> undo_stack; // earlier states of pic
bool modified = false;                                 // pic differs from the file

class ScrolledImage;
ScrolledImage* s;
edelib::ToolBar* bar;
int bar_width; // what the buttons of the toolbar take

int screen_x, screen_y, screen_w, screen_h;

// Directory list cache used in prevnext()
dirent **files;
int nfiles;


// Forward declaration of funcs for use from callbacks
void nextpic();
void prevpic();
void loadimage();
void showimage();
void fit_window(int width, int height);
void place_picture(int top);
void newdir();
bool discard_edits();
void rotate_left_cb(Fl_Widget*,void*);
void rotate_right_cb(Fl_Widget*,void*);
void rotate_180_cb(Fl_Widget*,void*);
void flip_h_cb(Fl_Widget*,void*);
void flip_v_cb(Fl_Widget*,void*);
void crop_cb(Fl_Widget*,void*);
void undo_cb(Fl_Widget*,void*);
void save_cb(Fl_Widget*,void*);
void saveas_cb(Fl_Widget*,void*);



// Callbacks for main menu
void next_cb(Fl_Widget*,void*) { if (discard_edits()) nextpic(); }
void prev_cb(Fl_Widget*,void*) { if (discard_edits()) prevpic(); }
void open_cb(Fl_Widget*,void*) {
	// construct filename filter
	char filter[FL_PATH_MAX];
	int n = snprintf(filter, FL_PATH_MAX, "%s(*.{%s", _("Image files"), supported[0]); // splitted for easier localization
	for (int i=1; supported[i] && n >= 0 && n < FL_PATH_MAX; i++)
		n += snprintf(filter + n, FL_PATH_MAX - n, ",%s", supported[i]);
	if (n >= 0 && n < FL_PATH_MAX)
		snprintf(filter + n, FL_PATH_MAX - n, "})");

	if (!discard_edits()) return;
	const char* f = fl_file_chooser(_("Choose image or directory"),filter,directory.c_str());
	if (!f) return;

	filename = f;
	newdir();
	loadimage();
}

void fullscreen_cb(Fl_Widget* b,void*) {
	static bool isfull=false;
	static int X,Y,W,H;
	if (isfull) {
		w->fullscreen_off(X,Y,W,H);
		isfull=false;
		bar->show();
		place_picture(bar->h());
	} else {
		X=w->x(); Y=w->y(); W=w->w(); H=w->h();
		// the picture alone on the whole screen
		bar->hide();
		place_picture(0);
		w->fullscreen();
		isfull=true;
	}
} 

void zoomin_cb(Fl_Widget* b,void*) { 
	if (zoomfactor>=1) zoomfactor += 0.2; else zoomfactor += zoomfactor/5; 
	autozoom=false; 
	showimage(); 

	if(shown && (shown->w() > w->w() || shown->h() > w->h() - bar->h()) && (w->w() < screen_w && w->h() < screen_h))
		fit_window(shown->w(), shown->h());
}

void zoomout_cb(Fl_Widget* b,void*) { 
	if (zoomfactor>=1) zoomfactor -= 0.2; else zoomfactor -= zoomfactor/5; 
	autozoom=false; 
	showimage(); 

	if(shown)
		fit_window(shown->w(), shown->h());
}
void zoomrestore_cb(Fl_Widget* b,void*) { zoomfactor = 1; autozoom=false; showimage(); }
void zoomauto_cb(Fl_Widget *b,void*) { autozoom = !autozoom; showimage(); } 
void exit_cb(Fl_Widget* b,void*) { if (discard_edits()) w->hide(); }

// Main popup menu
Fl_Menu_Item mainmenu[] = {
	{N_("&Open"),		FL_CTRL+'o',open_cb, 0, FL_MENU_DIVIDER},
	{N_("&Previous"),	FL_Page_Up,	  prev_cb},
	{N_("&Next"),		FL_Page_Down, next_cb,	0, 	FL_MENU_DIVIDER},
	{N_("Rotate &left"),	FL_CTRL+'l', rotate_left_cb},
	{N_("Rotate &right"),	FL_CTRL+'r', rotate_right_cb},
	{N_("Rotate 180\302\260"),	0,  rotate_180_cb},
	{N_("Flip &horizontally"),	0, flip_h_cb},
	{N_("Flip &vertically"),	0, flip_v_cb},
	{N_("&Crop to selection"),	FL_CTRL+'k', crop_cb},
	{N_("&Undo"),		FL_CTRL+'z', undo_cb, 0, FL_MENU_DIVIDER},
	{N_("&Save"),		FL_CTRL+'s', save_cb},
	{N_("Save &as..."),	FL_CTRL+FL_SHIFT+'s', saveas_cb, 0, FL_MENU_DIVIDER},
	{N_("&Zoom in"),		'+',    	 zoomin_cb},
	{N_("Zoom &out"),	'-',    	 zoomout_cb},
	{N_("Zoom &auto"),	FL_CTRL+'a', zoomauto_cb},
	{N_("&Restore"),		'/',    	 zoomrestore_cb,	0,	FL_MENU_DIVIDER},
	{N_("&Fullscreen"),	FL_F+11,    fullscreen_cb,	0,	FL_MENU_DIVIDER},
	{N_("&Exit"),		FL_Escape,  exit_cb},
	{0}
};

class ScrolledImage : public Fl_Scroll {
private:
	Fl_Box* b;
	Fl_Menu_Button* mb;

public:
	ScrolledImage(int x, int y, int w, int h, const char*l = 0)
	: Fl_Scroll(x,y,w,h,l), sel_(false), sx0_(0), sy0_(0), sx1_(0), sy1_(0) {
		align(FL_ALIGN_INSIDE|FL_ALIGN_CENTER);
		begin();
	
		b = new Fl_Box(x+w/2,y+h/2,0,0);

		mb = new Fl_Menu_Button (x,y,0,0); // inside, or the scroll would reach it
		mb->type(Fl_Menu_Button::POPUP3);
		mb->menu(0);
		mb->box(FL_NO_BOX);
	
		end();
		redraw();
	}

	void image(Fl_Image* a) { b->image(a); sel_ = false; }
	void image(Fl_Image& a) { b->image(a); sel_ = false; }
	Fl_Image* image() { return b->image(); }
	void label(const char* a) { 
		if (a) resizebox(0,0); // center label
		b->label(a); 
	}

	// Resize the box containing image
	void resizebox(int W, int H) {
		scroll_to(0, 0); // the box is placed from the top left corner
		int X=0,Y=0;
		int aw = w()-scrollbar.w(); int ah=h()-hscrollbar.h();
		if(aw>W) X=(aw-W)/2;
		if(ah>H) Y=(ah-H)/2;
		b->resize(x()+X,y()+Y,W,H);
	}
	
	void resize(int x,int y,int w,int h) {
		Fl_Scroll::resize(x,y,w,h);
		resizebox(b->w(),b->h()); // refresh image position
		redraw();
	}
	
	// The selection for Crop: a rectangle dragged with the left button, in widget coordinates
	// (kept as two corners; sel_ is set once the button has moved).
	bool sel_;
	int sx0_, sy0_, sx1_, sy1_;

	// The selection in pixels of the picture, clipped to it; false if empty
	bool selection(int &x, int &y, int &W, int &H) {
		if (!sel_ || !pic || zoomfactor <= 0) return false;
		int ax = (std::min(sx0_, sx1_) - b->x()), ay = (std::min(sy0_, sy1_) - b->y());
		int bx = (std::max(sx0_, sx1_) - b->x()), by = (std::max(sy0_, sy1_) - b->y());
		x = std::max(0, int(ax / zoomfactor)); y = std::max(0, int(ay / zoomfactor));
		int x2 = std::min(pic->w(), int(bx / zoomfactor)), y2 = std::min(pic->h(), int(by / zoomfactor));
		W = x2 - x; H = y2 - y;
		return W > 0 && H > 0;
	}
	void clear_selection() { sel_ = false; redraw(); }

	void draw() {
		Fl_Scroll::draw();
		if (!sel_) return;
		fl_push_clip(x(), y(), w(), h());
		fl_color(FL_WHITE);
		fl_line_style(FL_DASH, 1);
		fl_rect(std::min(sx0_, sx1_), std::min(sy0_, sy1_), std::abs(sx1_ - sx0_) + 1, std::abs(sy1_ - sy0_) + 1);
		fl_color(FL_BLACK);
		fl_line_style(FL_DOT, 1);
		fl_rect(std::min(sx0_, sx1_), std::min(sy0_, sy1_), std::abs(sx1_ - sx0_) + 1, std::abs(sy1_ - sy0_) + 1);
		fl_line_style(0);
		fl_pop_clip();
	}

	virtual int handle(int event) {
		if (event == FL_PUSH) {
			if(Fl::event_button()==3 && mb->menu()!=0) {
				mb->popup();
				return 1;
			}
			if (Fl::event_button()==1 && pic && Fl::event_inside(b)) {
				sx0_ = sx1_ = Fl::event_x();
				sy0_ = sy1_ = Fl::event_y();
				sel_ = false;
				redraw();
				return 1;
			}
		}
		else if (event == FL_DRAG && Fl::event_button()==1 && pic) {
			// keep the corner inside the picture
			sx1_ = std::max(b->x(), std::min(b->x() + b->w() - 1, Fl::event_x()));
			sy1_ = std::max(b->y(), std::min(b->y() + b->h() - 1, Fl::event_y()));
			sel_ = (sx1_ != sx0_ && sy1_ != sy0_);
			redraw();
			return 1;
		}
		else if (event == FL_RELEASE && Fl::event_button()==1) {
			return 1;
		}
		// sometimes PgUp and PgDown aren't handled
		else if (event == FL_SHORTCUT && mb->menu()!=0) {
			int key = Fl::event_key();
			if (key==FL_Page_Up || key==FL_Page_Down)
				return mb->handle(event);
		}
		return Fl_Scroll::handle(event);
	}

	void setmenu(Fl_Menu_Item* menu) {
		if (menu!=0) {
			mb->menu(menu);
		}
	}
};


// The picture takes the window below "top" (the toolbar, or nothing in fullscreen)
void place_picture(int top) {
	s->resize(0, top, w->w(), w->h() - top);
	w->init_sizes();
}

// Directory changed, get new directory from filename
void newdir() {
	// There must be at least one '/'
	const std::size_t slash = filename.rfind('/');
	directory = slash == std::string::npos ? "" : filename.substr(0, slash);
	// make prevnext() reread directory
	nfiles=0;
}


// Size the window for a picture of that size, never narrower than the toolbar
void fit_window(int width, int height) {
	if (w->fullscreen_active()) return;
	const int extra = bar->visible() ? bar->h() : 0;
	w->size(std::max(bar_width, std::min(width, screen_w)), std::min(height + extra, screen_h));
}

// The window title: file, size, zoom and whether there are unsaved edits
static void set_title() {
	char tmp[FL_PATH_MAX];
	if (!pic) return;
	const char *star = modified ? "*" : "";
	if (zoomfactor==1)
		snprintf(tmp,FL_PATH_MAX, "%s%s (%dx%d) - %s", star, fl_filename_name(filename.c_str()),pic->w(),pic->h(), _("View picture")); // splitted for easier localization
	else
		snprintf(tmp,FL_PATH_MAX, "%s%s (%dx%d) - %s %1.1fx - %s", star, fl_filename_name(filename.c_str()),pic->w(),pic->h(),_("zoom"),zoomfactor, _("View picture"));
	w->copy_label(tmp);
}

// Scale the picture to the zoom and show it
void showimage() {
	if (!pic) return;
	int realw=pic->w(), realh=pic->h();

	if (autozoom) {
		// Adjust zoom factor so picture fits inside window
		// When user switches to manual zooming, this factor will remain
		float fw=(float)s->w()/realw; float fh=(float)s->h()/realh;
		if (fw < fh) zoomfactor=fw; else zoomfactor=fh;
	}

	// Resample image to new size
	int scaledw=int(realw*zoomfactor);
	int scaledh=int(realh*zoomfactor);
	if (scaledw < 1) scaledw = 1;
	if (scaledh < 1) scaledh = 1;

	s->image(0); // the box must not point to the old image while it is replaced
	if (scaledw != realw || scaledh != realh)
		shown.reset(pic->copy(scaledw,scaledh));
	else
		shown.reset(pic->copy());

	s->resizebox(scaledw,scaledh);
	s->image(shown.get());
	s->label(0); // clear any previous labels
	s->redraw();
	set_title();
}

// Forget the picture (nothing is shown)
static void drop_picture() {
	s->image(0);
	shown.reset();
	pic.reset();
	undo_stack.clear();
	modified = false;
}

// Load the image given in char[] filename
void loadimage() {
	char tmp[FL_PATH_MAX]; // the string buffer

	drop_picture();
	Fl_Shared_Image *im = Fl_Shared_Image::get(filename.c_str()); // image type is autodetected now
	if (im) {
		pic.reset(edelib::image_to_rgb(im));
		im->release();
	}

	if (!pic) {
		if (DEBUG) fprintf(stderr, _("Fl_Shared_Image::get() failed!\n"));
		snprintf(tmp, FL_PATH_MAX, _("Can't load image %s\n"),filename.c_str());
		s->copy_label(tmp);
		s->redraw();
		return;
	}
	showimage();
}

// ---- Editing: every change keeps the previous state for Undo ----

// Replace the picture by the result of an edit (null: the edit did nothing)
static void apply_edit(std::unique_ptr<Fl_RGB_Image> result) {
	if (!result || !pic) return;
	undo_stack.push_back(std::move(pic));
	pic = std::move(result);
	modified = true;
	showimage();
}

void rotate_left_cb(Fl_Widget*,void*) { if (pic) apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_rotate90(pic.get(), false))); }
void rotate_right_cb(Fl_Widget*,void*) { if (pic) apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_rotate90(pic.get(), true))); }
void rotate_180_cb(Fl_Widget*,void*) { if (pic) apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_rotate180(pic.get()))); }
void flip_h_cb(Fl_Widget*,void*) { if (pic) apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_flip(pic.get(), true))); }
void flip_v_cb(Fl_Widget*,void*) { if (pic) apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_flip(pic.get(), false))); }

void undo_cb(Fl_Widget*,void*) {
	if (undo_stack.empty()) return;
	pic = std::move(undo_stack.back());
	undo_stack.pop_back();
	modified = !undo_stack.empty();
	showimage();
}

// The selected rectangle, in pixels of the picture; false if there is none
static bool selection(int &x, int &y, int &W, int &H) { return s->selection(x, y, W, H); }
static void clear_selection() { s->clear_selection(); }

void crop_cb(Fl_Widget*,void*) {
	int x, y, W, H;
	if (!pic || !selection(x, y, W, H)) {
		fl_message("%s", _("Drag with the left mouse button over the picture to select what to keep."));
		return;
	}
	clear_selection();
	apply_edit(std::unique_ptr<Fl_RGB_Image>(edelib::image_crop(pic.get(), x, y, W, H)));
}

// Write the picture as PNG (the only format FLTK writes)
static bool save_png(const char *path) {
	if (!pic) return false;
	if (fl_write_png(path, pic.get()) != 0) {
		fl_alert(_("Can't save the image %s"), path);
		return false;
	}
	return true;
}

static bool has_png_name(const char *name) {
	size_t n = strlen(name);
	return n > 4 && strcasecmp(name + n - 4, ".png") == 0;
}

bool saveas() {
	if (!pic) return false;
	Fl_Native_File_Chooser fc;
	fc.title(_("Save image"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
	fc.filter("PNG\t*.png\n");
	if (!directory.empty()) fc.directory(directory.c_str());
	if (!filename.empty()) {
		std::string suggestion = fl_filename_name(filename.c_str());
		size_t dot = suggestion.rfind('.');
		if (dot != std::string::npos) suggestion.erase(dot);
		fc.preset_file((suggestion + ".png").c_str());
	}
	if (fc.show() != 0) return false;
	std::string path = fc.filename();
	if (!has_png_name(path.c_str())) path += ".png";
	if (!save_png(path.c_str())) return false;
	filename = path;
	newdir();
	modified = false;
	undo_stack.clear();
	set_title();
	return true;
}

bool save() {
	if (!pic) return false;
	// only a PNG is written in place: another format is saved as a new PNG file
	if (filename.empty() || !has_png_name(filename.c_str())) return saveas();
	if (!save_png(filename.c_str())) return false;
	modified = false;
	undo_stack.clear();
	set_title();
	return true;
}

void save_cb(Fl_Widget*,void*) { save(); }
void saveas_cb(Fl_Widget*,void*) { saveas(); }

// Before the edits are lost (another file, exit): ask. false = the user cancelled.
bool discard_edits() {
	if (!modified) return true;
	switch (fl_choice("%s", _("Cancel"), _("Save"), _("Discard"), _("The picture has unsaved changes."))) {
		case 1: return save();
		case 2: return true;
		default: return false;
	}
}

// Get next/previous picture file in directory
// (universal func. to be called from nextpic() and prevpic() )
void prevnext(int direction) {
	char tmp[FL_PATH_MAX]; // the string buffer

	if (nfiles == 0) { // read directory
		nfiles = fl_filename_list(directory.c_str(),&files);
	}

	// Select next picture after current
	bool found=false;
	if (!filename.empty()) {
		const char* justname = fl_filename_name(filename.c_str());

		// this basically means: if direction is 1 go from first to last, else from last to first
		for (int i=(direction?0:nfiles-1); (direction?i<nfiles:i>=0); i+=(direction?1:-1)) {
			if (strncmp(justname,files[i]->d_name,FL_PATH_MAX) == 0) {
				found=true;
				continue; // skip to next file
			}
			if (found) {
				for (int j=0; supported[j]; j++) {
					snprintf(tmp,FL_PATH_MAX,"*.%s",supported[j]);
					if (fl_filename_match(files[i]->d_name,tmp)) {
						filename = directory + "/" + files[i]->d_name;
						loadimage();
						return;
					}
				}
			}
		}
	}

	if (found) { //this means that the current picture is the last/first in directory
		drop_picture();
		filename.clear();

		if (direction)
			s->label(_("This was the last picture.\nPress 'Next' again for first one."));
		else
			s->label(_("This was the first picture.\nPress 'Previous' again for last one."));
		s->redraw();
		return;

	} else {
		// Just give first (or last) picture in directory
		for (int i=(direction?0:nfiles-1); (direction?i<nfiles:i>=0); i+=(direction?1:-1)) {
			for (int j=0; supported[j]; j++) {
				snprintf(tmp,FL_PATH_MAX,"*.%s",supported[j]);
				if (fl_filename_match(files[i]->d_name,tmp)) {
					filename = directory + "/" + files[i]->d_name;
					loadimage();
					return;
				}
			}
		}
	}

	// Nothing found...
	if (DEBUG) fprintf(stderr, _("Nextpic() - nothing found\n"));

	drop_picture();
	filename.clear();
	snprintf(tmp,FL_PATH_MAX, _("No pictures in directory %s"),directory.c_str());
	s->copy_label(tmp);
	s->redraw();

	// Window title
	snprintf(tmp,FL_PATH_MAX, _("View picture - nothing found in %s"),directory.c_str());
	w->copy_label(tmp);
}

void nextpic() { prevnext(1); }
void prevpic() { prevnext(0); }

// The toolbar has the actions of the right-click menu
static void build_toolbar(int width) {
	bar = new edelib::ToolBar(0, 0, width);
	bar->add("document-open", _("Open"), open_cb);
	bar->add("go-previous", _("Previous picture"), prev_cb);
	bar->add("go-next", _("Next picture"), next_cb);
	bar->gap();
	bar->add("zoom-out", _("Zoom out"), zoomout_cb, nullptr, "-");
	bar->add("zoom-in", _("Zoom in"), zoomin_cb, nullptr, "+");
	bar->add("zoom-original", _("Original size"), zoomrestore_cb);
	bar->add("zoom-fit-page", _("Zoom to fit the window"), zoomauto_cb);
	bar->add("view-fullscreen", _("Fullscreen"), fullscreen_cb);
	bar->gap();
	bar->add("object-rotate-left", _("Rotate left"), rotate_left_cb);
	bar->add("object-rotate-right", _("Rotate right"), rotate_right_cb);
	bar->add("object-flip-horizontal", _("Flip horizontally"), flip_h_cb);
	bar->add("object-flip-vertical", _("Flip vertically"), flip_v_cb);
	bar->add("image-crop", _("Crop to selection"), crop_cb);
	bar->gap();
	bar->add("edit-undo", _("Undo"), undo_cb);
	bar->add("document-save", _("Save"), save_cb);
	bar->add("document-save-as", _("Save as"), saveas_cb);
	bar_width = bar->take(0) + 4;
	bar->finish();
}

int main (int argc, char **argv) {
	EDE_APPLICATION("ede-image-view");

	// Parse command line - this must come first
	int unknown=0;
	Fl::args(argc,argv,unknown);
	filename.clear(); directory.clear();
	if (unknown==argc)
		directory = env("HOME");
	else {
		if (strcmp(argv[unknown],"--help")==0) {
			printf(_("ede-image-view - EDE Image Viewer\nPart of Equinox Desktop Environment (EDE).\nCopyright (c) 2000-2007 EDE Authors.\n\nThis program is licenced under terms of the\nGNU General Public Licence version 2 or newer.\nSee COPYING for details.\n\n"));
			printf(_("Usage: ede-image-view [OPTIONS] [IMAGE_FILE]\n\n"));
			printf(_("Available options:\n%s\n"),Fl::help);
			return 1;
		}

		if (fl_filename_isdir(argv[unknown])) { // Param is directory
			directory = argv[unknown];
			if (directory[0] == '~' && directory[1] == '/') // expand home dir
				directory = std::string(env("HOME")) + (argv[unknown]+1);
			else if (directory[0] != '/') // relative path
				directory = std::string(env("PWD")) + "/" + argv[unknown];

		} else {
			filename = argv[unknown];
			if (filename[0] == '~' && filename[1] == '/') // expand home dir
				filename = std::string(env("HOME")) + (argv[unknown]+1);
			else if (filename[0] != '/') // relative filename
				filename = std::string(env("PWD")) + "/" + argv[unknown];

			newdir(); // rebuild char[] directory from filename
		}
	}

	fl_open_display();
	fl_register_images();
	zoomfactor=1; // defaults

	Fl::screen_xywh(screen_x, screen_y, screen_w, screen_h);
	
	// Main window

	// built wider than the toolbar: FLTK resizes the buttons from the first geometry
	const int initial_width = 800;
	w = new Fl_Double_Window(initial_width, 200 + edelib::ToolBar::HEIGHT, _("View picture"));
	build_toolbar(initial_width);
	s = new ScrolledImage(0,bar->h(),initial_width,200);
	s->color(33);
	s->labelcolor(FL_WHITE);
	ede_translate_menu(mainmenu);
	s->setmenu(mainmenu);
	w->callback([](Fl_Widget*, void*) { if (discard_edits()) w->hide(); });
	w->resizable(s);
	w->end();
	w->align(FL_ALIGN_INSIDE|FL_ALIGN_CENTER);
	w->size_range(bar_width, edelib::ToolBar::HEIGHT + 50);
	w->init_sizes();
	w->size(std::max(400, bar_width), w->h());


	// Check that file exists and open
	struct stat mstat;
	char tmp[FL_PATH_MAX];
	if (filename.empty()) { // Load directory
		if (stat(directory.c_str(), &mstat)!=0) {
			snprintf(tmp,FL_PATH_MAX, _("Directory not found:\n%s"),directory.c_str());
			s->label(tmp);
		} else
			nextpic();
	} else {
		if (stat(filename.c_str(), &mstat)!=0) {
			snprintf(tmp,FL_PATH_MAX, _("File not found:\n%s"),filename.c_str());
			s->label(tmp);
		} else
			loadimage();
	}

	// Resize window to image size or screen
	if (shown) // skip if file not found
		fit_window(shown->w(), shown->h());
	// Window manager should make sure that window is fully visible

	w->show(argc,argv);
	return Fl::run();
}

