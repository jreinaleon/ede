#include "EditorWindow.h"

#include "EditorWidget.h"
#include "config.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>

#include <cstdio>
#include <string_view>

namespace {
constexpr int kMenuHeight = 25;
constexpr int kStatusHeight = 22;
}

EditorWindow::EditorWindow(int w, int h) : Fl_Double_Window(w, h) {
    buffer_ = new Fl_Text_Buffer();

    menu_ = new Fl_Menu_Bar(0, 0, w, kMenuHeight);
    build_menu();

    editor_ = new EditorWidget(0, kMenuHeight, w,
                               h - kMenuHeight - kStatusHeight);
    editor_->buffer(buffer_);
    editor_->on_cursor_change = [this] { update_status(); };

    status_ = new Fl_Box(0, h - kStatusHeight, w, kStatusHeight);
    status_->box(FL_THIN_DOWN_BOX);
    status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    status_->labelsize(12);

    resizable(editor_);
    end();

    buffer_->add_modify_callback(buffer_modified_cb, this);
    callback(close_cb, this);
    size_range(300, 200);

    update_title();
    update_status();
}

EditorWindow::~EditorWindow() {
    // The editor is destroyed by the group; detach the buffer first,
    // since FLTK does not own it.
    buffer_->remove_modify_callback(buffer_modified_cb, this);
    editor_->buffer(nullptr);
    delete buffer_;
}

void EditorWindow::build_menu() {
    // File actions are added in 1.3; they stay inactive until then.
    menu_->add("&File/&New", FL_COMMAND + 'n', nullptr, this, FL_MENU_INACTIVE);
    menu_->add("&File/&Open...", FL_COMMAND + 'o', nullptr, this, FL_MENU_INACTIVE);
    menu_->add("&File/&Save", FL_COMMAND + 's', nullptr, this, FL_MENU_INACTIVE);
    menu_->add("&File/Save &As...", FL_COMMAND + FL_SHIFT + 's', nullptr, this,
               FL_MENU_INACTIVE | FL_MENU_DIVIDER);
    menu_->add("&File/&Quit", FL_COMMAND + 'q', quit_cb, this);

    menu_->add("&Edit/&Undo", FL_COMMAND + 'z', undo_cb, this);
    menu_->add("&Edit/&Redo", FL_COMMAND + FL_SHIFT + 'z', redo_cb, this,
               FL_MENU_DIVIDER);
    menu_->add("&Edit/Cu&t", FL_COMMAND + 'x', cut_cb, this);
    menu_->add("&Edit/&Copy", FL_COMMAND + 'c', copy_cb, this);
    menu_->add("&Edit/&Paste", FL_COMMAND + 'v', paste_cb, this,
               FL_MENU_DIVIDER);
    menu_->add("&Edit/Select &All", FL_COMMAND + 'a', select_all_cb, this);

    menu_->add("&Help/&About ede-glimmer", 0, about_cb, this);
}

void EditorWindow::update_status() {
    char text[128];
    std::snprintf(text, sizeof text, "  Line %d, Col %d    %s    Plain text",
                  editor_->cursor_line(), editor_->cursor_column(),
                  editor_->insert_mode() ? "INS" : "OVR");
    // Avoid redrawing the status bar when nothing changed.
    if (!status_->label() || std::string_view(status_->label()) != text)
        status_->copy_label(text);
}

void EditorWindow::update_title() {
    copy_label("Untitled - ede-glimmer");
}

void EditorWindow::close_cb(Fl_Widget *, void *data) {
    // Fl_Window closes on Escape by default; an editor must not.
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape)
        return;
    static_cast<EditorWindow *>(data)->hide();
}

void EditorWindow::quit_cb(Fl_Widget *, void *data) {
    static_cast<EditorWindow *>(data)->hide();
}

void EditorWindow::undo_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_undo(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::redo_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_redo(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::cut_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_cut(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::copy_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_copy(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::paste_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_paste(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::select_all_cb(Fl_Widget *, void *data) {
    Fl_Text_Editor::kf_select_all(0, static_cast<EditorWindow *>(data)->editor_);
}

void EditorWindow::about_cb(Fl_Widget *, void *) {
    fl_message_title("About ede-glimmer");
    fl_message("ede-glimmer %s\nCode editor for EDE, inspired by Glimmer.",
               EDE_GLIMMER_VERSION);
}

void EditorWindow::buffer_modified_cb(int, int, int, int, const char *,
                                      void *data) {
    // Programmatic changes (undo from the menu, paste) also move the cursor.
    static_cast<EditorWindow *>(data)->update_status();
}
