//
//
// Menu code for the Fast Light Tool Kit (FLTK).
//
// Copyright 1998-2006 by Bill Spitzak and others.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307
// USA.

// Warning: this menu code is quite a mess!

// This file contains code for implementing MenuItem, and for
// methods for bringing up popup menu hierarchies without using the
// MenuBase widget.

// Sun Studio wants this header
#ifdef __SUNPRO_CC
# include <stdio.h>
#endif

#include <string.h>

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Multi_Label.H>
#include <FL/fl_draw.H>

#include <edelib/MenuBase.h>
#include <edelib/MenuTooltip.h>

#include <vector>
#include <deque>


/* do not allow arrows to stretch; looks bad */
#define FLTK_FIXED_ARROW_SIZE 1

/* in FLTK */
extern char fl_draw_shortcut;

namespace edelib {

int MenuItem::size() const {
  const MenuItem* m = this;
  int nest = 0;
  for (;;) {
    if (!m->text) {
      if (!nest) return (m-this+1);
      nest--;
    } else if (m->flags & FL_SUBMENU) {
      nest++;
    }
    m++;
  }
}

const MenuItem* MenuItem::next(int n) const {
  if (n < 0) return 0; // this is so selected==-1 returns NULL
  const MenuItem* m = this;
  int nest = 0;
  if (!m->visible()) n++;
  while (n>0) {
    if (!m->text) {
      if (!nest) return m;
      nest--;
    } else if (m->flags&FL_SUBMENU) {
      nest++;
    }
    m++;
    if (!nest && m->visible()) n--;
  }
  return m;
}

#define LEADING 4 // extra vertical leading

// width of label, including effect of & characters and image if given
int MenuItem::measure(int* hp, const MenuBase* m) const {
  Fl_Label l = {}; // zero every field, including those added in FLTK 1.4
  l.value   = text;
  l.image   = 0;
  l.deimage = 0;
  l.type    = labeltype_;
  l.font    = labelsize_ || labelfont_ ? labelfont_ : uchar(m ? m->textfont() : FL_HELVETICA);
  l.size    = labelsize_ ? labelsize_ : m ? m->textsize() : (uchar)FL_NORMAL_SIZE;
  l.color   = FL_FOREGROUND_COLOR; // this makes no difference?
  fl_draw_shortcut = 1;
  int w = 0; int h = 0;
  l.measure(w, hp ? *hp : h);
  fl_draw_shortcut = 0;
  if (flags & (FL_MENU_TOGGLE|FL_MENU_RADIO)) w += 14;

  return w;
}

void MenuItem::draw(int x, int y, int w, int h, const MenuBase* m, int selected, int label_gap) const {
  Fl_Label l = {}; // zero every field, including those added in FLTK 1.4
  l.value   = text;
  l.image   = 0;
  l.deimage = 0;
  l.type    = labeltype_;
  l.font    = labelsize_ || labelfont_ ? labelfont_ : uchar(m ? m->textfont() : FL_HELVETICA);
  l.size    = labelsize_ ? labelsize_ : m ? m->textsize() : (uchar)FL_NORMAL_SIZE;
  l.color   = labelcolor_ ? labelcolor_ : m ? m->textcolor() : int(FL_FOREGROUND_COLOR);
  if (!active()) l.color = fl_inactive((Fl_Color)l.color);
  Fl_Color color = m ? m->color() : FL_GRAY;
  if (selected) {
    Fl_Color r = m ? m->selection_color() : FL_SELECTION_COLOR;
    Fl_Boxtype b = m && m->down_box() ? m->down_box() : FL_FLAT_BOX;
    if (fl_contrast(r,color)!=r) { // back compatability boxtypes
      if (selected == 2) { // menu title
	r = color;
	b = m ? m->box() : FL_UP_BOX;
      } else {
	r = (Fl_Color)(FL_COLOR_CUBE-1); // white
	l.color = fl_contrast((Fl_Color)labelcolor_, r);
      }
    } else {
      l.color = fl_contrast((Fl_Color)labelcolor_, r);
    }
    if (selected == 2) { // menu title
      fl_draw_box(b, x, y, w, h, r);
      x += 3;
      w -= 8;
    } else {
    // Sanel: stupid place to put tooltip handling, but MenuItem does not receive FL_ENTER event correctly
    if(tooltip() && activevisible()) {
        MenuTooltip::enter_area((Fl_Widget*)m, x, y, w, h, tooltip());
    } else
        MenuTooltip::current(0);

      fl_draw_box(b, x+1, y-(LEADING-2)/2, w-2, h+(LEADING-2), r);
    }
  }

  if (flags & (FL_MENU_TOGGLE|FL_MENU_RADIO)) {
    int d = (h - FL_NORMAL_SIZE + 1) / 2;
    int W = h - 2 * d;

    if (flags & FL_MENU_RADIO) {
      fl_draw_box(FL_ROUND_DOWN_BOX, x+2, y+d, W, W, FL_BACKGROUND2_COLOR);
      if (value()) {
	int tW = (W - Fl::box_dw(FL_ROUND_DOWN_BOX)) / 2 + 1;
	if ((W - tW) & 1) tW++;	// Make sure difference is even to center
	int td = Fl::box_dx(FL_ROUND_DOWN_BOX) + 1;
        if (Fl::scheme()) {
	  // Offset the radio circle...
	  td ++;

	  if (!strcmp(Fl::scheme(), "gtk+")) {
	    fl_color(FL_SELECTION_COLOR);
	    tW --;
	    fl_pie(x + td + 1, y + d + td - 1, tW + 3, tW + 3, 0.0, 360.0);
	    fl_arc(x + td + 1, y + d + td - 1, tW + 3, tW + 3, 0.0, 360.0);
	    fl_color(fl_color_average(FL_WHITE, FL_SELECTION_COLOR, 0.2f));
	  } else fl_color(labelcolor_);
	} else fl_color(labelcolor_);

	switch (tW) {
	  // Larger circles draw fine...
	  default :
            fl_pie(x + td + 2, y + d + td, tW, tW, 0.0, 360.0);
	    break;

          // Small circles don't draw well on many systems...
	  case 6 :
	    fl_rectf(x + td + 4, y + d + td, tW - 4, tW);
	    fl_rectf(x + td + 3, y + d + td + 1, tW - 2, tW - 2);
	    fl_rectf(x + td + 2, y + d + td + 2, tW, tW - 4);
	    break;

	  case 5 :
	  case 4 :
	  case 3 :
	    fl_rectf(x + td + 3, y + d + td, tW - 2, tW);
	    fl_rectf(x + td + 2, y + d + td + 1, tW, tW - 2);
	    break;

	  case 2 :
	  case 1 :
	    fl_rectf(x + td + 2, y + d + td, tW, tW);
	    break;
	}

	if (Fl::scheme() && !strcmp(Fl::scheme(), "gtk+")) {
	  fl_color(fl_color_average(FL_WHITE, FL_SELECTION_COLOR, 0.5));
	  fl_arc(x + td + 2, y + d + td, tW + 1, tW + 1, 60.0, 180.0);
	}
      }
    } else {
      fl_draw_box(FL_DOWN_BOX, x+2, y+d, W, W, FL_BACKGROUND2_COLOR);
      if (value()) {
	if (Fl::scheme() && !strcmp(Fl::scheme(), "gtk+")) {
	  fl_color(FL_SELECTION_COLOR);
	} else {
	  fl_color(labelcolor_);
	}
	int tx = x + 5;
	int tw = W - 6;
	int d1 = tw/3;
	int d2 = tw-d1;
	int ty = y + d + (W+d2)/2-d1-2;
	for (int n = 0; n < 3; n++, ty++) {
	  fl_line(tx, ty, tx+d1, ty+d1);
	  fl_line(tx+d1, ty+d1, tx+tw-1, ty+d1-d2+1);
	}
      }
    }

#if 0
    x += W + 3;
    w -= W + 3;
#endif

    // Sanel: make spaces only if we do not have icons at all or icon is too small
    if (!label_gap || label_gap < W + 3) {
      x += W + 3;
      w -= W + 3;
	}
  }

  // Sanel
  if (image() && (!(flags & (FL_MENU_TOGGLE|FL_MENU_RADIO)))) {
    // place image at the middle of the item
    int midy = (y + h) - h / 2;
    midy -= image()->h() / 2;

    x += 3;
    image()->draw(x, midy);

    // decrease so labels without icons does not have smaller gap
    label_gap -= 3;
  }

  // Sanel
  x += label_gap;

  if (!fl_draw_shortcut) fl_draw_shortcut = 1;
  l.draw(x+3, y, w>6 ? w-6 : 0, h, FL_ALIGN_LEFT);
  fl_draw_shortcut = 0;
}

/*
 * Conversion of an edelib menu to Fl_Menu_Item's: icons are kept with Fl_Multi_Label,
 * flags and submenus as they are.
 */
namespace {

struct FltkMenu {
	std::vector<Fl_Menu_Item>         items;
	std::vector<const MenuItem*>      origin;  /* edelib item for each entry */
	std::deque<Fl_Multi_Label>        labels;  /* stable addresses */

	/* converts one menu level; returns the terminating item of that level */
	const MenuItem *convert(const MenuItem *m) {
		for(; m && m->text; m++) {
			Fl_Menu_Item it;
			memset(&it, 0, sizeof(it));
			it.text        = m->text;
			it.shortcut_   = m->shortcut_;
			it.flags       = m->flags & ~FL_SUBMENU_POINTER;
			it.labeltype_  = m->labeltype_;
			it.labelfont_  = m->labelfont_;
			it.labelsize_  = m->labelsize_;
			it.labelcolor_ = m->labelcolor_;
			if(m->flags & (FL_SUBMENU | FL_SUBMENU_POINTER)) it.flags |= FL_SUBMENU;

			if(m->image_ && m->text && (m->labeltype_ == FL_NORMAL_LABEL)) {
				/* FLTK registers the image label type the first time Fl_Image::label() runs */
				static bool image_type_registered = false;
				if(!image_type_registered) {
					Fl_Menu_Item scratch;
					memset(&scratch, 0, sizeof(scratch));
					m->image_->label(&scratch);
					image_type_registered = true;
				}

				labels.emplace_back();
				Fl_Multi_Label &ml = labels.back();
				ml.labela = (const char*)m->image_;
				ml.typea  = _FL_IMAGE_LABEL;
				ml.labelb = m->text;
				ml.typeb  = FL_NORMAL_LABEL;
				ml.label(&it);
			}

			items.push_back(it);
			origin.push_back(m);

			if(m->flags & FL_SUBMENU_POINTER) {
				convert((const MenuItem*)m->user_data_);
				terminate();
			} else if(m->flags & FL_SUBMENU) {
				m = convert(m + 1);
				terminate();
			}
		}
		return m;
	}

	void terminate(void) {
		Fl_Menu_Item end;
		memset(&end, 0, sizeof(end));
		items.push_back(end);
		origin.push_back(NULL);
	}
};

}

static const MenuItem *wayland_pulldown(const MenuItem *menu, int X, int Y, int W, int H,
										const MenuBase *pbutton, const MenuItem *title, int menubar)
{
	FltkMenu fm;
	fm.convert(menu);
	fm.terminate();

	Fl_Menu_Item t;
	memset(&t, 0, sizeof(t));
	if(title) t.text = title->text;

	/*
	 * FLTK positions the popup relative to the Fl_Menu_ it gets; a hidden
	 * Fl_Menu_Button in the same place stands for the edelib widget and gives
	 * the menu its look.
	 */
	Fl_Menu_Button *proxy = NULL;
	Fl_Group *group = pbutton ? pbutton->parent() : NULL;
	if(group) {
		Fl_Group *cur = Fl_Group::current();
		Fl_Group::current(NULL);
		proxy = new Fl_Menu_Button(pbutton->x(), pbutton->y(), pbutton->w(), pbutton->h());
		Fl_Group::current(cur);
		proxy->hide();
		proxy->textfont(pbutton->textfont());
		proxy->textsize(pbutton->textsize());
		proxy->textcolor(pbutton->textcolor());
		proxy->down_box(pbutton->down_box());
		proxy->color(pbutton->color());
		proxy->selection_color(pbutton->selection_color());
		group->add(proxy);
	}

	const Fl_Menu_Item *r = fm.items[0].pulldown(X, Y, W, H, NULL, proxy, title ? &t : NULL, menubar);

	if(proxy) {
		group->remove(proxy);
		delete proxy;
	}

	if(!r) return NULL;
	size_t i = (size_t)(r - fm.items.data());
	return (i < fm.origin.size()) ? fm.origin[i] : NULL;
}

/*
 * EDE runs on Wayland only: popups must be xdg_popup surfaces attached to their parent
 * window, which FLTK's own menu code creates. The edelib menu is converted to
 * Fl_Menu_Item's and FLTK shows it.
 */
const MenuItem* MenuItem::pulldown(
    int X, int Y, int W, int H,
    const MenuItem* /*initial_item*/,
    const MenuBase* pbutton,
    const MenuItem* t,
    int menubar) const
{
  return wayland_pulldown(this, X, Y, W, H, pbutton, t, menubar);
}

const MenuItem*
MenuItem::popup(
  int X, int Y,
  const char* title,
  const MenuItem* picked,
  const MenuBase* but
  ) const
{
  static MenuItem dummy; // static so it is all zeros
  dummy.text = title;
  return pulldown(X, Y, 0, 0, picked, but, title ? &dummy : 0);
}

// Search only the top level menu for a shortcut.  Either &x in the
// label or the shortcut fields are used:
const MenuItem* MenuItem::find_shortcut(int* ip) const {
  const MenuItem* m = first();
  if (m) for (int ii = 0; m->text; m = m->next(), ii++) {
    if (m->activevisible()) {
      if (Fl::test_shortcut(m->shortcut_)
	 || Fl_Widget::test_shortcut(m->text)) {
	if (ip) *ip=ii;
	return m;
      }
    }
  }
  return 0;
}

// Recursive search of all submenus for anything with this key as a
// shortcut.  Only uses the shortcut field, ignores &x in the labels:
const MenuItem* MenuItem::test_shortcut() const {
  const MenuItem* m = first();
  const MenuItem* ret = 0;
  if (m) for (; m->text; m = m->next()) {
    if (m->activevisible()) {
      // return immediately any match of an item in top level menu:
      if (Fl::test_shortcut(m->shortcut_)) return m;
      // if (Fl_Widget::test_shortcut(m->text)) return m;
      // only return matches from lower menu if nothing found in top menu:
      if (!ret && m->submenu()) {
	const MenuItem* s =
	  (m->flags&FL_SUBMENU) ? m+1:(const MenuItem*)m->user_data_;
	ret = s->test_shortcut();
      }
    }
  }
  return ret;
}

}
