/*
 * Rounded corners for the controls of EDE programs (theme.rounded).
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __EDELIB_ROUNDED_H__
#define __EDELIB_ROUNDED_H__

#include "edelib-global.h"

namespace edelib {

/**
 * Turn rounded corners on or off for the FLTK boxes of buttons, fields and frames (up, down,
 * thin, engraved and border boxes), whatever the FLTK scheme. It applies to the whole
 * program and stays on after Fl::scheme() is called again. A box that covers its whole window
 * (menus, popups, the panel) stays square, because nothing is painted behind its corners.
 *
 * EDE_APPLICATION and edelib::Window call it with the theme.rounded key of the database.
 */
EDELIB_API void rounded_corners(bool on);

}
#endif
