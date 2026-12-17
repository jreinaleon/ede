// SPDX-License-Identifier: GPL-2.0-or-later
// A picture from the pixmaps folder (XPM files, loaded by FLTK).

#ifndef EXBILL_PICTURE_H
#define EXBILL_PICTURE_H

#include <FL/Fl_Image.H>

class Picture {
public:
    Fl_Image *pix = nullptr;
    int width = 0;
    int height = 0;

    void draw(int x, int y) const
    {
        if (pix != nullptr)
            pix->draw(x, y);
    }
    void draw_centred(int x, int y) const { draw(x - width / 2, y - height / 2); }

    // Loads name.xpm, or name_<index>.xpm when index is not negative. Exits
    // when the file cannot be loaded: the game cannot run without its pictures.
    void load(const char *name, int index = -1);
};

#endif
