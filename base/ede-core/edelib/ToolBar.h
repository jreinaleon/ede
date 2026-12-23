// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

#ifndef EDELIB_TOOLBAR_H
#define EDELIB_TOOLBAR_H

#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>

#include "edelib-global.h"

namespace edelib {

/**
 * Give \p w the icon \p name of the current icon theme (freedesktop name, such as
 * "document-save"), \p size pixels wide, beside its label if it has one. The widget owns the
 * image. Loads the default icon theme if none is loaded. Returns false, and leaves the widget as
 * it was, when the theme lacks the icon.
 */
EDELIB_API bool button_icon(Fl_Widget *w, const char *name, int size = 16);

/**
 * A row of buttons below a menu bar. The buttons do not take the focus: whatever a toolbar does
 * must also be in a menu or on a key. The tooltip is what a screen reader reads for a button
 * that only shows an icon.
 */
class EDELIB_API ToolBar : public Fl_Group {
public:
	static constexpr int HEIGHT = 32;

	/** Starts the group: add the buttons, then call finish(). */
	ToolBar(int X, int Y, int W);

	/** A button with an icon only; \p fallback is shown when the theme lacks the icon. */
	Fl_Button *add(const char *icon, const char *tooltip, Fl_Callback *callback, void *data = nullptr,
	               const char *fallback = nullptr);

	/** A button with a label, with an icon before it when \p icon is given and found. */
	Fl_Button *add_text(const char *label, const char *tooltip, Fl_Callback *callback,
	                    void *data = nullptr, const char *icon = nullptr);

	/** Separate the next button from the previous one. */
	void gap();

	/** Add any other widget: \p width of the bar is taken for it, at position next_x(). */
	int take(int width);

	/** The stretchable space after the last button; ends the group. */
	void finish();

private:
	Fl_Button *button(int width, const char *tooltip, Fl_Callback *callback, void *data);
	int next_;
};

} // namespace edelib
#endif
