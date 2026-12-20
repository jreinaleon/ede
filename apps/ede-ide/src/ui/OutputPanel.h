// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Output of build commands, with clickable error locations.
#pragma once

#include "BuildCommand.h"

#include <FL/Fl_Group.H>

#include <functional>
#include <string>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Hold_Browser;

namespace glimmer {

class OutputPanel : public Fl_Group {
public:
    OutputPanel(int x, int y, int w, int h);

    // Start a new run: clears the list and shows the title.
    void begin_run(const std::string &title, const std::string &dir);
    // Append output text (may contain partial lines).
    void append(const std::string &text);
    // Finish the run with the exit status.
    void end_run(int status);
    void add_message(const std::string &line, Fl_Color color);
    void clear();

    // Select the next or previous line with a location; returns false if
    // there is none.
    bool next_location(bool forward);

    std::function<void(const OutputLocation &, const std::string &dir)> on_location;
    std::function<void()> on_stop;
    std::function<void()> on_close;

    void set_running(bool running);
    int count_errors() const { return errors_; }
    int count_warnings() const { return warnings_; }

private:
    Fl_Box *title_;
    Fl_Button *stop_;
    Fl_Button *close_;
    Fl_Hold_Browser *list_;
    std::string pending_;
    std::string dir_;
    std::vector<OutputLocation> locations_;  // index stored in item data
    int errors_ = 0;
    int warnings_ = 0;

    void add_line(const std::string &line);
    void activate_line(int index);
    static void list_cb(Fl_Widget *w, void *data);
};

}  // namespace glimmer
