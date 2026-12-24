// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "OutputPanel.h"

#include "Paths.h"
#include "ede-ide-config.h"

#if HAVE_EDETERM
#include <Terminal.h>
#endif

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Hold_Browser.H>

#include <cstdint>

namespace glimmer {

namespace {
constexpr int kHeader = 22;
// Characters that Fl_Browser would read as formatting codes.
constexpr char kFormatChar = '\x01';
}  // namespace

OutputPanel::OutputPanel(int x, int y, int w, int h) : Fl_Group(x, y, w, h) {
    box(FL_FLAT_BOX);
    // Header in its own group so the buttons stay at the right edge.
    Fl_Group *header = new Fl_Group(x, y, w, kHeader);
    title_ = new Fl_Box(x + 4, y, w - 120, kHeader);
    title_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    title_->labelsize(12);
    title_->label(_("Output"));
    stop_ = new Fl_Button(x + w - 112, y + 2, 60, kHeader - 4, _("Stop"));
    stop_->labelsize(12);
    stop_->tooltip(_("Stop the running command"));
    stop_->deactivate();
    stop_->callback([](Fl_Widget *, void *d) {
        auto *p = static_cast<OutputPanel *>(d);
        if (p->on_stop)
            p->on_stop();
    }, this);
    close_ = new Fl_Button(x + w - 48, y + 2, 44, kHeader - 4, _("Hide"));
    close_->labelsize(12);
    close_->tooltip(_("Hide the output panel"));
    close_->callback([](Fl_Widget *, void *d) {
        auto *p = static_cast<OutputPanel *>(d);
        if (p->on_close)
            p->on_close();
    }, this);
    header->resizable(title_);
    header->end();
    list_ = new Fl_Hold_Browser(x, y + kHeader, w, h - kHeader);
    list_->format_char(kFormatChar);
    list_->textfont(FL_COURIER);
    list_->textsize(12);
    list_->callback(list_cb, this);
    list_->when(FL_WHEN_RELEASE_ALWAYS);
#if HAVE_EDETERM
    term_ = new edeterm::Terminal(x, y + kHeader, w, h - kHeader);
    term_->hide();
    term_->on_exit = [this](int status) {
        const std::string msg = status == 0 ? std::string(_("Finished successfully"))
                              : status > 128 ? _("Stopped (signal ") + std::to_string(status - 128) + ")"
                              : _("Finished with exit status ") + std::to_string(status);
        term_->print("\r\n[" + msg + "]\r\n");
        set_running(false);
        if (on_terminal_exit)
            on_terminal_exit(status);
    };
#endif
    resizable(list_);
    end();
}

void OutputPanel::clear() {
    list_->clear();
    locations_.clear();
    pending_.clear();
    errors_ = warnings_ = 0;
}

bool OutputPanel::run_in_terminal(const std::string &command, const std::string &dir) {
#if HAVE_EDETERM
    list_->hide();
    term_->show();
    title_->copy_label(command.c_str());
    redraw();
    if (!term_->start({"/bin/sh", "-c", command}, dir))
        return false;  // the terminal says why
    set_running(true);
    term_->take_focus();
    return true;
#else
    static_cast<void>(command);
    static_cast<void>(dir);
    return false;
#endif
}

bool OutputPanel::terminal_running() const {
#if HAVE_EDETERM
    return term_->running();
#else
    return false;
#endif
}

void OutputPanel::stop_terminal() {
#if HAVE_EDETERM
    if (!term_->running())
        return;
    term_->stop();  // on_exit is not called for this
    term_->print(std::string("\r\n[") + _("Stopped") + "]\r\n");
    set_running(false);
#endif
}

void OutputPanel::show_list() {
#if HAVE_EDETERM
    term_->hide();
    list_->show();
    redraw();
#endif
}

void OutputPanel::begin_run(const std::string &title, const std::string &dir) {
    show_list();
    clear();
    dir_ = dir;
    title_->copy_label(title.c_str());
    add_message("$ " + title + _("   (in ") + tilde_path(dir) + ")", FL_DARK_BLUE);
    set_running(true);
}

void OutputPanel::set_running(bool running) {
    if (running)
        stop_->activate();
    else
        stop_->deactivate();
}

void OutputPanel::add_message(const std::string &line, Fl_Color color) {
    std::string item;
    item += kFormatChar;
    item += 'C';
    item += std::to_string(unsigned(color));
    item += kFormatChar;
    item += '.';  // end of formatting: the text follows as is
    item += line;
    list_->add(item.c_str());
    list_->bottomline(list_->size());
}

void OutputPanel::add_line(const std::string &raw) {
    std::string line = raw;
    // Drop terminal colour codes ("\033[...m") some tools print.
    std::string clean;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '\033' && i + 1 < line.size() && line[i + 1] == '[') {
            size_t e = i + 2;
            while (e < line.size() && !(line[e] >= '@' && line[e] <= '~'))
                e++;
            i = e;
            continue;
        }
        if (line[i] == '\r' || line[i] == kFormatChar)
            continue;
        clean += line[i];
    }
    auto loc = parse_output_line(clean);
    std::string item;
    item += kFormatChar;
    if (loc && loc->is_error) {
        item += "C";
        item += std::to_string(unsigned(FL_DARK_RED));
        item += kFormatChar;
        errors_++;
    } else if (loc && loc->is_warning) {
        item += "C";
        item += std::to_string(unsigned(fl_darker(FL_DARK_YELLOW)));
        item += kFormatChar;
        warnings_++;
    } else if (loc) {
        item += "C";
        item += std::to_string(unsigned(FL_DARK_BLUE));
        item += kFormatChar;
    }
    item += '.';
    item += clean;
    void *data = nullptr;
    if (loc) {
        locations_.push_back(*loc);
        data = reinterpret_cast<void *>(static_cast<intptr_t>(locations_.size()));
    }
    list_->add(item.c_str(), data);
}

void OutputPanel::append(const std::string &text) {
    pending_ += text;
    size_t a = 0;
    for (;;) {
        size_t nl = pending_.find('\n', a);
        if (nl == std::string::npos)
            break;
        add_line(pending_.substr(a, nl - a));
        a = nl + 1;
    }
    pending_.erase(0, a);
    list_->bottomline(list_->size());
}

void OutputPanel::end_run(int status) {
    if (!pending_.empty()) {
        add_line(pending_);
        pending_.clear();
    }
    std::string msg;
    if (status == 0)
        msg = _("Finished successfully");
    else if (status > 128)
        msg = _("Stopped (signal ") + std::to_string(status - 128) + ")";
    else
        msg = _("Finished with exit status ") + std::to_string(status);
    if (errors_ || warnings_)
        msg += "  -  " + std::to_string(errors_) + _(" error(s), ") + std::to_string(warnings_) +
               _(" warning(s)");
    add_message(msg, status == 0 ? FL_DARK_GREEN : FL_DARK_RED);
    set_running(false);
}

void OutputPanel::activate_line(int index) {
    if (index < 1 || index > list_->size())
        return;
    auto v = reinterpret_cast<intptr_t>(list_->data(index));
    if (v <= 0 || size_t(v) > locations_.size())
        return;
    if (on_location)
        on_location(locations_[size_t(v) - 1], dir_);
}

void OutputPanel::list_cb(Fl_Widget *, void *data) {
    auto *p = static_cast<OutputPanel *>(data);
    p->activate_line(p->list_->value());
}

bool OutputPanel::next_location(bool forward) {
    int n = list_->size();
    if (n == 0)
        return false;
    show_list();
    int cur = list_->value();
    for (int k = 1; k <= n; k++) {
        int i = forward ? cur + k : cur - k;
        // Wrap around.
        i = ((i - 1) % n + n) % n + 1;
        if (reinterpret_cast<intptr_t>(list_->data(i)) > 0) {
            list_->value(i);
            list_->middleline(i);
            activate_line(i);
            return true;
        }
    }
    return false;
}

}  // namespace glimmer
