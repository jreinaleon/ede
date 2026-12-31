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

#ifndef __EDELIB_MESSAGEBOX_H__
#define __EDELIB_MESSAGEBOX_H__

#include "edelib-global.h"

#include <FL/Fl_Window.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Pixmap.H>
#include <memory>

#define MSGBOX_MAX_BUTTONS 4 // Max buttons in dialog

#define MSGBOX_ICON_ERROR    "dialog-error"
#define MSGBOX_ICON_INFO     "dialog-information"
#define MSGBOX_ICON_PASSWORD "dialog-password"
#define MSGBOX_ICON_WARNING  "dialog-warning"
#define MSGBOX_ICON_QUESTION "dialog-question"

namespace edelib {

/**
 * \ingroup widgets
 * \enum MessageBoxType
 * \brief Type of MessageBox dialog
 */
enum MessageBoxType {
	MSGBOX_PLAIN = 0,             ///< Plain dialog
	MSGBOX_INPUT,                 ///< Dialog with input field
	MSGBOX_INPUT_SECRET           ///< Dialog with secret input field
};

/**
 * \ingroup widgets
 * \enum MessageBoxButtonType
 * \brief Type of added button to MessageBox class
 */
enum MessageBoxButtonType {
	MSGBOX_BUTTON_PLAIN = 0,      ///< Ordinary button (Fl_Button)
	MSGBOX_BUTTON_RETURN          ///< Button with 'enter' shortcut (Fl_Return_Button)
};

/**
 * \ingroup widgets
 * \enum MessageBoxIconType
 * \brief Type of the icon in message box
 */
enum MessageBoxIconType {
	MSGBOX_ICON_TYPE_INFO = 0,    ///< Info-like icon
	MSGBOX_ICON_TYPE_ALERT,       ///< Alert-like icon
	MSGBOX_ICON_TYPE_QUESTION,    ///< Question-like icon
	MSGBOX_ICON_TYPE_INPUT,       ///< Input-like icon
	MSGBOX_ICON_TYPE_PASSWORD     ///< Password-like icon
};

/**
 * \ingroup widgets
 * \class MessageBox
 * \brief Standard dialog
 *
 * MessageBox builds an ordinary modal dialog: an icon, a text, optionally an input field
 * and up to MSGBOX_MAX_BUTTONS buttons (FLTK's fl_choice() stops at three and cannot choose
 * the default button or use a themed icon). The window resizes to fit the text and the
 * labels of the buttons.
 *
 * \code
 *    MessageBox mb;
 *    mb.set_text("Delete the file?");
 *    mb.set_theme_icon(MSGBOX_ICON_WARNING);
 *    mb.add_button("&No", MSGBOX_BUTTON_RETURN);
 *    mb.add_button("&Yes");
 *    if(mb.run() == 1) {
 *       // 'Yes' was pressed
 *    }
 * \endcode
 *
 * Buttons are counted from the right: the first added is the right-most and run() returns 0
 * for it, the second one is placed on its left and run() returns 1, and so on. Closing the
 * window gives -1.
 *
 * With MSGBOX_INPUT or MSGBOX_INPUT_SECRET (typed characters hidden) the dialog has an input
 * field, read with get_input() after run().
 */
class EDELIB_API MessageBox : public Fl_Window {
private:
	Fl_Box* img;
	Fl_Box* txt;
	Fl_Input* inpt;
	Fl_Group* gr;
	std::unique_ptr<Fl_Pixmap> pix;

	MessageBoxType mbt;

	int nbuttons;
	int b_start;
	Fl_Button* buttons[MSGBOX_MAX_BUTTONS];

	void init(void);
	void fix_sizes(void);
	void place_button(Fl_Button* b, MessageBoxButtonType bt);
	void set_xpm_icon(const char* const* arr);
	bool set_icon(const char* path);

	void add(Fl_Widget*) { } // in case someone tries to be too smart

public:
	/**
	 * Constructor which initialize internal data
	 * \param t is MessageBoxType type
	 */
	MessageBox(MessageBoxType t = MSGBOX_PLAIN);

	/**
	 * Clears internal data
	 */
	~MessageBox();

	/**
	 * Set message text
	 * \param t is message text
	 */
	void set_text(const char* t);

	/**
	 * Set the icon from the icon theme (see the MSGBOX_ICON_* names). Returns false and keeps
	 * the dialog without icon if the theme has no such icon or the icon loader is not started.
	 */
	bool set_theme_icon(const char* name);

	/**
	 * Set the icon for the kind of dialog: the themed name given to set_themed_icons() or, if
	 * none was given, a built-in picture.
	 */
	void set_icon_from_type(MessageBoxIconType type);

	/**
	 * Text typed in the input field. It is valid while the dialog exists. Returns NULL for
	 * MSGBOX_PLAIN.
	 */
	const char* get_input(void);

	/** Set the text of the input field (does nothing for MSGBOX_PLAIN). */
	void set_input(const char* txt);

	/**
	 * Add a button, placed on the left of the previously added ones.
	 * \param l is the label (with '&' for the shortcut)
	 * \param bt MSGBOX_BUTTON_RETURN makes it the button Enter activates
	 */
	void add_button(const char* l, MessageBoxButtonType bt = MSGBOX_BUTTON_PLAIN);

	/**
	 * Runs dialog until pressed some of it's buttons or the window was closed.
	 * \return -1 if the window was closed, or the number of the pressed button, starting from 0
	 * \param center if set, dialog will be centered at the screen
	 */
	int run(bool center = true);

	/**
	 * Set icon names used by IconTheme.
	 * \param msg is icon for message()
	 * \param alert is icon for alert()
	 * \param ask is icon for MSGBOX_ICON_TYPE_QUESTION
	 * \param input is icon for MSGBOX_ICON_TYPE_INPUT
	 * \param password is icon for MSGBOX_ICON_TYPE_PASSWORD
	 */
	static void set_themed_icons(const char* msg, const char* alert = 0, const char* ask = 0, 
			const char* input = 0, const char* password = 0);
};

/**
 * Display message dialog in printf form.
 * \related MessageBox
 */
EDELIB_API void message(const char* fmt, ...);

/**
 * Display dialog with alert message; in printf form.
 * \related MessageBox
 */
EDELIB_API void alert(const char* fmt, ...);

/**
 * Display question dialog. Return 1 if user clicked 'Yes' or 0 if
 * user clicked 'No' or closed dialog.
 * \related MessageBox
 */
EDELIB_API int ask(const char* fmt, ...);

/**
 * Ask before doing something that cannot be taken back: the question, a button named after the
 * action and Cancel, which Enter and Escape choose. The window is as large as its contents.
 * True only if the action button was pressed.
 * \related MessageBox
 */
EDELIB_API bool confirm(const char* title, const char* question, const char* action);

/**
 * Display dialog with input field with 'OK' and 'Cancel' buttons.
 * If 'OK' is pressed (but input field is not empty), it will return
 * pointer to that data. Pointer is pointing to static memory and must
 * not be freed. If 'Cancel' was pressed (or dialog closed without pressing
 * any buttons) it will return NULL.
 * \related MessageBox
 */
EDELIB_API const char* input(const char* fmt, const char* deflt = 0, ...);

}
#endif
