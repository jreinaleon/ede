/*
 * Rounded corners for EDE programs (the theme.rounded* keys).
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

class Db;

/** What is rounded; each part is a setting of its own. */
struct RoundedOptions {
	/** theme.rounded: the FLTK boxes of buttons, fields and frames, whatever the scheme */
	bool controls = false;
	/** theme.rounded_menus: the outer corners of menus */
	bool menus = false;
	/** theme.rounded_popups: the outer corners of popup windows (RoundedPopup) and tooltips */
	bool popups = false;
	/** theme.rounded_panel: the outer corners of the panel bar (RoundedPanel) */
	bool panel = false;
};

/**
 * A window inherits this to have its outer corners follow theme.rounded_popups. The window's
 * own box must cover it whole and be one of the boxes listed in Rounded.cpp.
 */
struct EDELIB_API RoundedPopup {
	virtual ~RoundedPopup();
};

/** The same for the panel bar: theme.rounded_panel. */
struct EDELIB_API RoundedPanel {
	virtual ~RoundedPanel();
};

/** Turn the rounding of each part on or off, for the whole program. */
EDELIB_API void rounded_apply(const RoundedOptions &options);

/**
 * Apply the theme.rounded* keys of an open database. A key that is not there counts as off.
 * EDE_APPLICATION and edelib::Window call it.
 */
EDELIB_API void rounded_from_db(const Db &db);

/** The same, opening the database: for programs that use neither of those two. */
EDELIB_API void rounded_corners_from_settings();

}
#endif
