// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "FindBar.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Input.H>

namespace glimmer {

namespace {

// Input that reports Enter and Shift+Enter instead of inserting them.
class BarInput : public Fl_Input {
public:
    using Fl_Input::Fl_Input;
    std::function<void(bool shift)> on_enter;
    int handle(int e) override {
        if (e == FL_KEYBOARD &&
            (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter)) {
            if (on_enter)
                on_enter(Fl::event_state(FL_SHIFT) != 0);
            return 1;
        }
        return Fl_Input::handle(e);
    }
};

constexpr int kLabelW = 64;
constexpr int kPad = 4;

}  // namespace

FindBar::FindBar(int x, int y, int w) : Fl_Group(x, y, w, kRowHeight) {
    box(FL_THIN_UP_BOX);
    int bh = kRowHeight - 2 * kPad;

    auto *find = new BarInput(x + kLabelW, y + kPad, 200, bh, _("Find:"));
    find->labelsize(12);
    find->textsize(13);
    find->when(FL_WHEN_CHANGED);
    find->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_find)
            b->on_find(true, true);
    }, this);
    find->on_enter = [this](bool shift) {
        if (on_find)
            on_find(!shift, false);
    };
    find_ = find;

    next_ = new Fl_Button(0, y + kPad, 26, bh, "@>");
    next_->tooltip(_("Find next (Enter, F3, Ctrl+G)"));
    next_->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_find)
            b->on_find(true, false);
    }, this);
    prev_ = new Fl_Button(0, y + kPad, 26, bh, "@<");
    prev_->tooltip(_("Find previous (Shift+Enter, Shift+F3, Ctrl+Shift+G)"));
    prev_->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_find)
            b->on_find(false, false);
    }, this);

    auto opt_cb = [](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_find)
            b->on_find(true, true);
    };
    case_ = new Fl_Check_Button(0, y + kPad, 90, bh, _("Match case"));
    case_->labelsize(12);
    case_->callback(opt_cb, this);
    word_ = new Fl_Check_Button(0, y + kPad, 106, bh, _("Whole word"));
    word_->labelsize(12);
    word_->callback(opt_cb, this);
    regex_ = new Fl_Check_Button(0, y + kPad, 70, bh, _("Regex"));
    regex_->labelsize(12);
    regex_->tooltip(_("Regular expression (ECMAScript syntax; $1 in the replacement)"));
    regex_->callback(opt_cb, this);

    msg_ = new Fl_Box(0, y + kPad, 100, bh);
    msg_->labelsize(12);
    msg_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

    close_ = new Fl_Button(0, y + kPad, bh, bh, "@1+");
    close_->labelsize(10);
    close_->tooltip(_("Close (Escape)"));
    close_->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_close)
            b->on_close();
    }, this);

    auto *rep = new BarInput(x + kLabelW, y + kRowHeight + kPad, 200, bh, _("Replace:"));
    rep->labelsize(12);
    rep->textsize(13);
    rep->on_enter = [this](bool) {
        if (on_replace)
            on_replace();
    };
    replace_ = rep;
    replace_btn_ = new Fl_Button(0, 0, 70, bh, _("Replace"));
    replace_btn_->labelsize(12);
    replace_btn_->tooltip(_("Replace the match and find the next one"));
    replace_btn_->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_replace)
            b->on_replace();
    }, this);
    replace_all_btn_ = new Fl_Button(0, 0, 80, bh, _("Replace All"));
    replace_all_btn_->labelsize(12);
    replace_all_btn_->callback([](Fl_Widget *, void *d) {
        auto *b = static_cast<FindBar *>(d);
        if (b->on_replace_all)
            b->on_replace_all();
    }, this);
    selection_ = new Fl_Check_Button(0, 0, 100, bh, _("In selection"));
    selection_->labelsize(12);
    replace_label_ = nullptr;
    end();
    layout_children();
}

void FindBar::layout_children() {
    int X = x(), Y = y(), W = w();
    int bh = kRowHeight - 2 * kPad;
    int close_x = X + W - kPad - bh;
    close_->resize(close_x, Y + kPad, bh, bh);
    // Row 1: input, arrows, options, message.
    int opts_w = case_->w() + word_->w() + regex_->w();
    int input_w = std::max(120, std::min(320, W - kLabelW - 60 - opts_w - 160));
    find_->resize(X + kLabelW, Y + kPad, input_w, bh);
    int cx = X + kLabelW + input_w + kPad;
    prev_->resize(cx, Y + kPad, 26, bh);
    next_->resize(cx + 28, Y + kPad, 26, bh);
    cx += 60;
    case_->resize(cx, Y + kPad, case_->w(), bh);
    cx += case_->w();
    word_->resize(cx, Y + kPad, word_->w(), bh);
    cx += word_->w();
    regex_->resize(cx, Y + kPad, regex_->w(), bh);
    cx += regex_->w();
    msg_->resize(cx + kPad, Y + kPad, std::max(10, close_x - cx - 2 * kPad), bh);
    // Row 2: replacement.
    int ry = Y + kRowHeight + kPad;
    replace_->resize(X + kLabelW, ry, input_w, bh);
    int rx = X + kLabelW + input_w + kPad;
    replace_btn_->resize(rx, ry, replace_btn_->w(), bh);
    rx += replace_btn_->w() + 2;
    replace_all_btn_->resize(rx, ry, replace_all_btn_->w(), bh);
    rx += replace_all_btn_->w() + kPad;
    selection_->resize(rx, ry, selection_->w(), bh);
    for (Fl_Widget *wd : {static_cast<Fl_Widget *>(replace_), static_cast<Fl_Widget *>(replace_btn_),
                          static_cast<Fl_Widget *>(replace_all_btn_),
                          static_cast<Fl_Widget *>(selection_)}) {
        if (replace_mode_)
            wd->show();
        else
            wd->hide();
    }
}

void FindBar::resize(int x, int y, int w, int h) {
    Fl_Widget::resize(x, y, w, h);  // children are placed by hand
    layout_children();
}

void FindBar::open(bool replace, const std::string &text) {
    replace_mode_ = replace;
    if (!text.empty())
        find_->value(text.c_str());
    layout_children();
    show();
    find_->take_focus();
    find_->insert_position(0, find_->size());  // select all
    message("");
}

std::string FindBar::pattern() const { return find_->value(); }
std::string FindBar::replacement() const { return replace_->value(); }
bool FindBar::in_selection() const { return selection_->value() != 0; }

SearchOptions FindBar::options() const {
    SearchOptions o;
    o.match_case = case_->value();
    o.whole_word = word_->value();
    o.regex = regex_->value();
    return o;
}

void FindBar::set_options(const SearchOptions &o) {
    case_->value(o.match_case);
    word_->value(o.whole_word);
    regex_->value(o.regex);
}

void FindBar::message(const std::string &text, bool error) {
    msg_->copy_label(text.c_str());
    msg_->labelcolor(error ? FL_RED : FL_FOREGROUND_COLOR);
    msg_->redraw();
    if (find_) {
        find_->color(error && !text.empty() ? fl_color_average(FL_RED, FL_BACKGROUND2_COLOR, 0.25f)
                                            : FL_BACKGROUND2_COLOR);
        find_->redraw();
    }
}

int FindBar::handle(int event) {
    if (event == FL_KEYBOARD && Fl::event_key() == FL_Escape) {
        if (on_close)
            on_close();
        return 1;
    }
    return Fl_Group::handle(event);
}

}  // namespace glimmer
