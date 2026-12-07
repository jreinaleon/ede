// Main window: menu bar, editor and status bar.
#pragma once

#include <FL/Fl_Double_Window.H>

class Fl_Box;
class Fl_Menu_Bar;
class Fl_Text_Buffer;
class EditorWidget;

class EditorWindow : public Fl_Double_Window {
public:
    EditorWindow(int w, int h);
    ~EditorWindow() override;

    void update_status();
    void update_title();

private:
    Fl_Menu_Bar *menu_ = nullptr;
    EditorWidget *editor_ = nullptr;
    Fl_Box *status_ = nullptr;
    Fl_Text_Buffer *buffer_ = nullptr;

    void build_menu();

    static void close_cb(Fl_Widget *w, void *data);
    static void quit_cb(Fl_Widget *w, void *data);
    static void undo_cb(Fl_Widget *w, void *data);
    static void redo_cb(Fl_Widget *w, void *data);
    static void cut_cb(Fl_Widget *w, void *data);
    static void copy_cb(Fl_Widget *w, void *data);
    static void paste_cb(Fl_Widget *w, void *data);
    static void select_all_cb(Fl_Widget *w, void *data);
    static void about_cb(Fl_Widget *w, void *data);
    static void buffer_modified_cb(int pos, int inserted, int deleted,
                                   int restyled, const char *deleted_text,
                                   void *data);
};
