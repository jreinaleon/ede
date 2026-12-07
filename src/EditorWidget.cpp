#include "EditorWidget.h"

#include <FL/Fl_Text_Buffer.H>

EditorWidget::EditorWidget(int x, int y, int w, int h)
    : Fl_Text_Editor(x, y, w, h) {
    textfont(FL_COURIER);
    textsize(14);
}

int EditorWidget::handle(int event) {
    int ret = Fl_Text_Editor::handle(event);
    if (on_cursor_change)
        on_cursor_change();
    return ret;
}

int EditorWidget::cursor_line() const {
    Fl_Text_Buffer *buf = buffer();
    if (!buf)
        return 1;
    return buf->count_lines(0, insert_position()) + 1;
}

int EditorWidget::cursor_column() const {
    Fl_Text_Buffer *buf = buffer();
    if (!buf)
        return 1;
    int pos = insert_position();
    return buf->count_displayed_characters(buf->line_start(pos), pos) + 1;
}
