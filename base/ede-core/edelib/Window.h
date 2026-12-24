/*
 *
 * Window class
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

#ifndef __EDELIB_WINDOW_H__
#define __EDELIB_WINDOW_H__

#include "edelib-global.h"
#include <FL/Fl_Double_Window.H>

namespace edelib {

/**
 * \enum WindowComponents
 * \brief What will be loaded with Window
 */
enum WindowComponents {
	WIN_INIT_NONE       = (1 << 1),                               ///< Only the EDE settings
	WIN_INIT_ICON_THEME = (1 << 2),                               ///< Load IconTheme code
	WIN_INIT_IMAGES     = (1 << 3),                               ///< Call fl_register_images
	WIN_INIT_ALL        = (WIN_INIT_ICON_THEME | WIN_INIT_IMAGES) ///< Load above
};

/**
 * \class Window
 * \brief Window class
 *
 * This is the window class EDE programs use. It loads the icon theme, registers the image
 * formats and applies the desktop settings from the <i>theme.*</i> keys of the database (user configuration
 * first, then the system one):
 *  - Fltk/Background - set FL_BACKGROUND color
 *  - Fltk/Background2 - set FL_BACKGROUND2 color
 *  - Fltk/Foreground - set FL_FOREGROUND color
 *  - Fltk/FontSize - set font size
 *  - Fltk/Scheme - set FLTK scheme
 *  - Net/IconThemeName - load icon theme with the given name
 *
 * A settings tool that rewrites the file calls foreign_callback_call("ede-settings") and
 * open windows apply it again.
 *
 * Make sure to call single_buffer() before show() if you want to change single/double buffering scheme.
 *
 * \note Due some FLTK issues, when font size was changed (via Fltk/FontSize), window will not be redrawn
 * (actually, it can't be redrawn), so window has to be closed and opened again.
 */
class EDELIB_API Window : public Fl_Double_Window {
private:
	bool sbuffer;
	int  loaded_components;

	void init(int component);
public:
	/**
	 * Constructor
	 */
	Window(int X, int Y, int W, int H, const char* l = 0, int component = WIN_INIT_ALL);

	/**
	 * Constructor
	 */
	Window(int W, int H, const char* l = 0, int component = WIN_INIT_ALL);

	/**
	 * Destructor
	 */
	virtual ~Window();

	/**
	 * Returns loaded parts given in WindowComponents
	 */
	int component(void) { return loaded_components; }

	/**
	 * Apply the theme.* keys again (done automatically on foreign_callback_call("ede-settings"))
	 */
	void reload_settings(void);

	/**
	 * Show a window
	 */
	virtual void show(void);

	/**
	 * Show a window, parsing FLTK command line options
	 */
	virtual void show(int argc, char** argv) { Fl_Window::show(argc, argv); }

	/**
	 * Set window to be single buffered (default is double buffered); call before show()
	 */
	void single_buffer(bool s) { sbuffer = s; }

	/**
	 * Returns true if window is single buffered
	 */
	bool single_buffer(void) { return sbuffer; }

	/**
	 * Returns true if window is double buffered
	 */
	bool double_buffer(void) { return !single_buffer(); }

	/**
	 * Flush window content. If you inherit this class and re-implement flush(),
	 * make sure you call this flush() not the one from Fl_Window or Fl_Double_Window.
	 */
	virtual void flush(void) {
		if(!sbuffer)
			Fl_Double_Window::flush();
		else
			Fl_Window::flush();
	}

	/**
	 * Resize window. If you inherit this class and re-implement resize(),
	 * make sure you call this resize() not the one from Fl_Window or Fl_Double_Window.
	 */
	virtual void resize(int X, int Y, int W, int H) {
		if(!sbuffer)
			Fl_Double_Window::resize(X, Y, W, H);
		else
			Fl_Window::resize(X, Y, W, H);
	}

	/**
	 * Hide window. If you inherit this class and re-implement hide(),
	 * make sure you call this hide() not the one from Fl_Window or Fl_Double_Window.
	 */
	virtual void hide(void) {
		if(!sbuffer)
			Fl_Double_Window::hide();
		else
			Fl_Window::hide();
	}
};

}
#endif
