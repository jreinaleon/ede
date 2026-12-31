/*
 *
 * Message dialog
 * Copyright (c) 2005-2007 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h> 
#include <string>

#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Pixmap.H>

#include <edelib/MessageBox.h>
#include <edelib/IconLoader.h>
#include <edelib/Nls.h>
#include <edelib/Debug.h>

#include "icons/info.xpm"
#include "icons/critical.xpm"
#include "icons/question.xpm"

#define MAX_TXT_W 365 // Max text width before dialog is started to be resized
#define MIN_TXT_W 225 // Min text width; used by Fl_Input mostly
#define WIN_W 310 
#define WIN_H 110

namespace edelib {

#define BUF_LEN 256
static char internal_buf[BUF_LEN];
static char internal_ret_buf[BUF_LEN];

static char msg_icon[BUF_LEN]    = {0};
static char alert_icon[BUF_LEN]  = {0};
static char ask_icon[BUF_LEN]    = {0};
static char input_icon[BUF_LEN]  = {0};
static char passwd_icon[BUF_LEN] = {0};

MessageBox::MessageBox(MessageBoxType t) : Fl_Window(WIN_W, WIN_H),
	img(0), txt(0), inpt(0), mbt(t), nbuttons(0) {
	begin();
		gr = new Fl_Group(0, 0, w(), h());
		init();
	end();
}

MessageBox::~MessageBox() = default;

void MessageBox::init(void) {
	gr->begin();
	img = new Fl_Box(10, 10, 60, 55);

	if(mbt == MSGBOX_PLAIN) {
		txt = new Fl_Box(75, 10, MIN_TXT_W, img->h());
	} else {
		txt = new Fl_Box(75, 10, MIN_TXT_W, 25);
		inpt = new Fl_Input(75, 40, MIN_TXT_W, 25);

		if(mbt == MSGBOX_INPUT_SECRET)
			inpt->type(FL_SECRET_INPUT);
	}

	txt->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);

	b_start = w() - 10;
	gr->end();
}

void MessageBox::place_button(Fl_Button* b, MessageBoxButtonType bt) {

	int W = 0, H = 0;

	fl_font(b->labelfont(), b->labelsize());
	fl_measure(b->label(), W, H);

	if(W > 90) {
		W += 10; // some spaces between label an button edges
		W += 10;
		b_start -= W;
	} else {
		W = 90;
		b_start -= W;
	}

	b->resize(b_start, 75, W, 25);
	b_start -= 5; // space between buttons

	gr->add(b);
	buttons[nbuttons] = b;
	nbuttons++;
}

void MessageBox::add_button(const char* l, MessageBoxButtonType bt) {
	if(nbuttons >= MSGBOX_MAX_BUTTONS)
		return;

	Fl_Button* bb;

	// button will resized anyway
	if(bt == MSGBOX_BUTTON_RETURN)
		bb = new Fl_Return_Button(1, 1, 1, 1);
	else
		bb = new Fl_Button(1, 1, 1, 1);

	bb->label(l);

	place_button(bb, bt);
}

void MessageBox::fix_sizes(void) { 
	int W = MAX_TXT_W, H = 0, step = 0;
	int xdiff = 0, ydiff = 0;

	// This means that last added button goes beyond X=10 (in negative).
	if(b_start < 10)
		step = -b_start + 5; // 5 is addition as diff from edge

	fl_font(txt->labelfont(), txt->labelsize());
	fl_measure(txt->label(), W, H);

	if(W > txt->w())
		xdiff = W - txt->w();
	else
		W = txt->w(); // use MIN_TXT_W

	if(H > img->h()) {
		ydiff = H - img->h();
		if(inpt)
			ydiff += 30; // uh...
	} else {
		// use size from img
		if(!inpt)
			H = img->h();
		else
			H = txt->h(); // or default size, so it can nice lay with inpt
	}

	if(inpt)
		inpt->resize(inpt->x(), inpt->y() + ydiff, W + step, inpt->h());

	txt->size(W + step, H);

	// force group to not resize any children or will mess everything up
	gr->resizable(0);

	gr->size(w() + xdiff + step, h() + ydiff);
	size(w() + xdiff + step, h() + ydiff);

	/* fixed size: the layout does not follow resizes, and maximizing would only add empty space */
	size_range(w(), h(), w(), h());

	for(int n = 0; n < nbuttons; n++)
		buttons[n]->position(buttons[n]->x() + xdiff + step, buttons[n]->y() + ydiff);
}

int MessageBox::run(bool center) {
	fix_sizes();

	if(center) {
		int X, Y, W, H;
		Fl::screen_xywh(X, Y, W, H);
		position(W/2 - w()/2, H/2 - h()/2);
	}

	show();

	Fl_Widget* widget;
	int ret = -1;
	while(1) {
		widget = Fl::readqueue();
		if(!widget) {
			Fl::wait();
		} else if(widget == this) {
			ret = -1;
			goto dialog_end;
		} else {
			for(int n = 0; n < nbuttons; n++) {
				if(buttons[n] == widget) {
					ret = n;
					goto dialog_end;
				}
			}
		}
	}

dialog_end:
	hide();
	return ret;
}

void MessageBox::set_text(const char* t) {
	txt->copy_label(t);
}

bool MessageBox::set_icon(const char* path) {
	Fl_Image* ii = Fl_Shared_Image::get(path);
	if(!ii)
		return false;

	img->image(ii);
	return true;
}

bool MessageBox::set_theme_icon(const char* name) {
	E_RETURN_VAL_IF_FAIL(IconLoader::inited(), false);

	std::string p = IconLoader::get_path(name, ICON_SIZE_MEDIUM);
	if(p.empty())
		return false;

	return set_icon(p.c_str());
}

void MessageBox::set_xpm_icon(const char* const* arr) {
	auto next = std::make_unique<Fl_Pixmap>(arr);
	img->image(next.get());
	pix = std::move(next);
}


/* Themed icon name set with set_themed_icons() for this kind of dialog; empty if none. */
static const char* themed_name(MessageBoxIconType t) {
	switch(t) {
		case MSGBOX_ICON_TYPE_ALERT:    return alert_icon;
		case MSGBOX_ICON_TYPE_QUESTION: return ask_icon;
		case MSGBOX_ICON_TYPE_INPUT:    return input_icon;
		case MSGBOX_ICON_TYPE_PASSWORD: return passwd_icon;
		default:                        return msg_icon;
	}
}

/* Built-in picture used when there is no themed icon. */
static const char* const* builtin_xpm(MessageBoxIconType t) {
	switch(t) {
		case MSGBOX_ICON_TYPE_ALERT:    return critical_xpm;
		case MSGBOX_ICON_TYPE_QUESTION:
		case MSGBOX_ICON_TYPE_INPUT:
		case MSGBOX_ICON_TYPE_PASSWORD: return question_xpm;
		default:                        return info_xpm;
	}
}

void MessageBox::set_icon_from_type(MessageBoxIconType t) {
	const char* name = themed_name(t);

	if(name[0] != 0)
		set_theme_icon(name);
	else
		set_xpm_icon(builtin_xpm(t));
}

const char* MessageBox::get_input(void) {
	E_RETURN_VAL_IF_FAIL(inpt != NULL, NULL);
	return inpt->value();
}

void MessageBox::set_input(const char* t) {
	if(inpt)
		inpt->value(t);
}

/* static */
void MessageBox::set_themed_icons(const char* msg, const char* alert, const char* ask, 
			const char* input, const char* password) 
{
	strlcpy(msg_icon, msg, BUF_LEN);
	strlcpy(alert_icon, alert, BUF_LEN);
	strlcpy(ask_icon, ask, BUF_LEN);
	strlcpy(input_icon, input, BUF_LEN);
	strlcpy(passwd_icon, password, BUF_LEN);
}

/*
 * The functions below show FLTK's own dialogs (fl_message(), fl_alert(), fl_choice() and
 * fl_input()). FLTK copies the icon box returned by fl_message_icon() into every dialog, so the
 * themed icon is put there for one dialog only and the box is restored afterwards: plain
 * fl_*() calls elsewhere in the program keep FLTK's default icon.
 */
/*
 * FLTK's own dialogs (buttons, input boxes and the file chooser) are translated through these
 * pointers. Called once at start by EDE_APPLICATION, so that dialogs a program opens with plain
 * FLTK calls are translated too.
 */
void translate_fltk_labels(void) {
	fl_close  = _("&Close");
	fl_no     = _("&No");
	fl_yes    = _("&Yes");
	fl_ok     = _("&OK");
	fl_cancel = _("&Cancel");

	Fl_File_Chooser::add_favorites_label     = _("Add to Favorites");
	Fl_File_Chooser::all_files_label         = _("All Files (*)");
	Fl_File_Chooser::custom_filter_label     = _("Custom Filter");
	Fl_File_Chooser::existing_file_label     = _("Please choose an existing file!");
	Fl_File_Chooser::favorites_label         = _("Favorites");
	Fl_File_Chooser::filename_label          = _("Filename:");
	Fl_File_Chooser::filesystems_label       = _("File Systems");
	Fl_File_Chooser::manage_favorites_label  = _("Manage Favorites");
	Fl_File_Chooser::new_directory_label     = _("New Directory?");
	Fl_File_Chooser::new_directory_tooltip   = _("Create a new directory.");
	Fl_File_Chooser::preview_label           = _("Preview");
	Fl_File_Chooser::save_label              = _("Save");
	Fl_File_Chooser::show_label              = _("Show:");
	Fl_File_Chooser::hidden_label            = _("Show hidden files");
}

namespace {

class FltkDialogIcon {
private:
	Fl_Widget* box_;
	Fl_Boxtype old_box_;
	Fl_Align old_align_;
	Fl_Shared_Image* shared_;
	std::unique_ptr<Fl_Pixmap> pix_;

public:
	FltkDialogIcon(MessageBoxIconType t) : box_(fl_message_icon()), old_box_(box_->box()), old_align_(box_->align()), shared_(0) {
		const char* name = themed_name(t);

		if(name[0] != 0 && IconLoader::inited()) {
			std::string p = IconLoader::get_path(name, ICON_SIZE_MEDIUM);
			if(!p.empty())
				shared_ = Fl_Shared_Image::get(p.c_str());
		}

		if(shared_)
			box_->image(shared_);
		else {
			pix_ = std::make_unique<Fl_Pixmap>(builtin_xpm(t));
			box_->image(pix_.get());
		}

		/*
		 * The picture replaces FLTK's letter and its frame. It is drawn as a backdrop, centred in
		 * the icon box: as an ordinary label image FLTK keeps room under it for one line of the
		 * empty label (40 points high), which pushed the picture above the box, to the top edge.
		 */
		box_->label("");
		box_->box(FL_NO_BOX);
		box_->align(FL_ALIGN_IMAGE_BACKDROP);
	}

	~FltkDialogIcon() {
		box_->image(0);
		box_->label(0);
		box_->box(old_box_);
		box_->align(old_align_);

		if(shared_) shared_->release();
	}
};

/*
 * FLTK's dialogs are as wide as their longest line and do not wrap: break long lines at
 * spaces, at about 35 times the font size, so that the box fits on the screen. A single word
 * longer than that is left whole.
 */
std::string wrap_text(const char* text) {
	fl_font(fl_message_font_, fl_message_size_ == -1 ? FL_NORMAL_SIZE : fl_message_size_);
	const double limit = 35.0 * fl_size();

	std::string out, line, word;
	for(const char* p = text; ; p++) {
		if(*p != ' ' && *p != '\n' && *p != '\0') {
			word += *p;
			continue;
		}

		std::string longer = line.empty() ? word : line + ' ' + word;
		if(!line.empty() && fl_width(longer.c_str()) > limit) {
			out += line + '\n';
			line = word;
		} else {
			line = longer;
		}
		word.clear();

		if(*p != ' ') {
			out += line;
			line.clear();
			if(*p == '\0')
				break;
			out += '\n';
		}
	}
	return out;
}

}

void message(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(internal_buf, BUF_LEN, fmt, ap);
	va_end(ap);

	translate_fltk_labels();
	FltkDialogIcon icon(MSGBOX_ICON_TYPE_INFO);
	fl_message("%s", wrap_text(internal_buf).c_str());
}

void alert(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(internal_buf, BUF_LEN, fmt, ap);
	va_end(ap);

	translate_fltk_labels();
	FltkDialogIcon icon(MSGBOX_ICON_TYPE_ALERT);
	fl_alert("%s", wrap_text(internal_buf).c_str());
}

int ask(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(internal_buf, BUF_LEN, fmt, ap);
	va_end(ap);

	translate_fltk_labels();
	FltkDialogIcon icon(MSGBOX_ICON_TYPE_QUESTION);

	/* first button is the right-most one; closing the window or Escape gives 0 */
	return fl_choice("%s", fl_no, fl_yes, 0, wrap_text(internal_buf).c_str()) == 1 ? 1 : 0;
}

bool confirm(const char* title, const char* question, const char* action) {
	const int pad = 15, button_h = 28, button_min = 100;
	translate_fltk_labels();

	std::string text = wrap_text(question);
	/* "@" starts a symbol in a FLTK label: doubled, it is the character itself */
	for(std::string::size_type at = 0; (at = text.find('@', at)) != std::string::npos; at += 2)
		text.insert(at, 1, '@');

	/* the window is as large as what it says and its two buttons, and no more */
	fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
	int text_w = 0, text_h = 0, action_w = 0, cancel_w = 0, label_h = 0;
	fl_measure(text.c_str(), text_w, text_h);
	fl_measure(action, action_w, label_h);
	fl_measure(fl_cancel, cancel_w, label_h);
	text_w += 8; /* the margin FLTK keeps inside a label */
	action_w = action_w + 30 > button_min ? action_w + 30 : button_min;
	cancel_w = cancel_w + 30 > button_min ? cancel_w + 30 : button_min;

	const int buttons_w = action_w + pad + cancel_w;
	const int w = (text_w > buttons_w ? text_w : buttons_w) + 2 * pad;
	const int h = text_h + button_h + 3 * pad;
	bool accepted = false;

	Fl_Double_Window window(w, h);
	window.copy_label(title);
	Fl_Box box(pad, pad, w - 2 * pad, text_h);
	box.copy_label(text.c_str());
	box.align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	Fl_Button yes(w - pad - cancel_w - pad - action_w, h - pad - button_h, action_w, button_h);
	yes.copy_label(action);
	yes.callback([](Fl_Widget* widget, void* result) {
		*static_cast<bool*>(result) = true;
		widget->window()->hide();
	}, &accepted);
	/* Enter, Escape and the close button all leave things as they are */
	Fl_Return_Button no(w - pad - cancel_w, h - pad - button_h, cancel_w, button_h, fl_cancel);
	no.callback([](Fl_Widget* widget, void*) { widget->window()->hide(); });
	window.end();
	window.size_range(w, h, w, h);
	window.set_modal();
	no.take_focus();
	window.hotspot(&window);
	window.show();
	while(window.shown()) Fl::wait();
	return accepted;
}

const char* input(const char *fmt, const char *deflt, ...) {
	va_list ap;
	va_start(ap, deflt);
	vsnprintf(internal_buf, BUF_LEN, fmt, ap);
	va_end(ap);

	translate_fltk_labels();
	FltkDialogIcon icon(MSGBOX_ICON_TYPE_INPUT);

	const char* ret = fl_input("%s", deflt, internal_buf);
	if(!ret)
		return NULL;

	/* FLTK's buffer is reused by the next dialog */
	strncpy(internal_ret_buf, ret, BUF_LEN);
	internal_ret_buf[BUF_LEN-1] = 0;

	return internal_ret_buf;
}

}
