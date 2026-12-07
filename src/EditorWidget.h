// Text editor widget: Fl_Text_Editor that reports cursor changes.
#pragma once

#include <FL/Fl_Text_Editor.H>

#include <functional>

class EditorWidget : public Fl_Text_Editor {
public:
    EditorWidget(int x, int y, int w, int h);

    // Called after every event the editor handles, so the owner can
    // refresh things that depend on the cursor (status bar, etc.).
    std::function<void()> on_cursor_change;

    int handle(int event) override;

    // 1-based line and column of the insert position.
    // The column counts characters, not display cells.
    int cursor_line() const;
    int cursor_column() const;
};
