// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eCasino: the solitaire window (FLTK 1.4).

#pragma once

#include "cards.h"
#include "solitaire.h"

#include <FL/Fl_Double_Window.H>

#include <string>

class Fl_Box;
class Fl_Button;
class Fl_Choice;

namespace ecasino {

class SolitaireTable;

class SolitaireWindow final : public Fl_Double_Window {
public:
    explicit SolitaireWindow(const Images &images);

    // What the program does when this window closes.
    [[nodiscard]] Next next() const noexcept { return next_; }

private:
    void new_game();
    void leave(Next next);
    void sync();

    solitaire::Game game_;
    SolitaireTable *table_ = nullptr;
    Fl_Choice *draw_choice_ = nullptr;
    Fl_Button *undo_button_ = nullptr;
    Fl_Box *status_ = nullptr;
    std::string status_text_;
    Next next_ = Next::quit;
    bool won_shown_ = false;
};

} // namespace ecasino
