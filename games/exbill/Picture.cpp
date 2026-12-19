// SPDX-License-Identifier: GPL-2.0-or-later

#include "Picture.h"
#include "dialogs.h"
#include "objects.h"

#include <FL/Fl_Shared_Image.H>

#include <array>
#include <cstdlib>
#include <string>

#ifndef EXBILL_DATA_DIR
#define EXBILL_DATA_DIR "/usr/local/share/ede-games/exbill"
#endif

void Picture::load(const char *name, int index)
{
    std::string file = std::string(EXBILL_DATA_DIR) + "/pixmaps/" + name;
    if (index >= 0)
        file += "_" + std::to_string(index);
    file += ".xpm";

    Fl_Shared_Image *img = Fl_Shared_Image::get(file.c_str());
    if (img == nullptr) {
        std::array<char, 512> text{};
        format_into(text.data(), text.size(), _("Cannot open %s\n"), file.c_str());
        message_text(text.data());
        std::exit(1);
    }
    pix = img;
    width = img->w();
    height = img->h();
}
