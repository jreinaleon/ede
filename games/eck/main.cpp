// SPDX-License-Identifier: GPL-2.0-or-later
// eColourKiller main window (FLTK 1.4).

#include "Nls.h"
#include "Board.h"

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Enumerations.H>

#include <string>
#include "Version.h"

namespace {

constexpr int kWindowWidth = 640;
constexpr int kWindowHeight = 400;
constexpr int kPanelWidth = 100;
constexpr int kMargin = 5;
constexpr int kButtonHeight = 25;
constexpr int kFieldHeight = 20;
constexpr int kLabelSpace = 15;

class MainWindow final : public Fl_Double_Window {
public:
    MainWindow()
        : Fl_Double_Window(kWindowWidth, kWindowHeight, "eColourKiller")
    {
        board_ = new Board(0, 0, kWindowWidth - kPanelWidth, kWindowHeight);
        add(board_);

        new_button_ = new Fl_Button(0, 0, 0, 0, _("New game"));
        new_button_->callback([](Fl_Widget *, void *data) {
            static_cast<Board *>(data)->new_game();
        }, board_);
        add(new_button_);

        exit_button_ = new Fl_Button(0, 0, 0, 0, _("Exit"));
        exit_button_->callback([](Fl_Widget *w, void *) {
            w->window()->hide();
        });
        add(exit_button_);

        score_output_ = new Fl_Output(0, 0, 0, 0, _("Score:"));
        score_output_->align(FL_ALIGN_TOP | FL_ALIGN_LEFT);
        add(score_output_);

        selected_output_ = new Fl_Output(0, 0, 0, 0, _("Selected:"));
        selected_output_->align(FL_ALIGN_TOP | FL_ALIGN_LEFT);
        add(selected_output_);

        board_->on_score_changed([this](int score) {
            score_output_->value(std::to_string(score).c_str());
        });
        board_->on_selection_changed([this](int count) {
            selected_output_->value(std::to_string(count).c_str());
        });

        score_output_->value(std::to_string(board_->score()).c_str());
        selected_output_->value("0");

        resizable(board_);
        size_range(240, 150);
        layout_children();
    }

    void resize(int x, int y, int w, int h) override
    {
        Fl_Double_Window::resize(x, y, w, h);
        layout_children();
    }

private:
    void layout_children()
    {
        const int width = w();
        const int height = h();
        const int panel_x = width - kPanelWidth + kMargin;
        const int field_w = kPanelWidth - 2 * kMargin;

        board_->resize(0, 0, width - kPanelWidth, height);

        new_button_->resize(panel_x, kMargin, field_w, kButtonHeight);
        exit_button_->resize(panel_x, kMargin + kButtonHeight + kMargin, field_w, kButtonHeight);

        score_output_->resize(panel_x, kMargin + 2 * (kButtonHeight + kMargin) + kLabelSpace,
                              field_w, kFieldHeight);
        selected_output_->resize(panel_x, height - kMargin - kFieldHeight,
                                 field_w, kFieldHeight);
    }

    Board *board_ = nullptr;
    Fl_Button *new_button_ = nullptr;
    Fl_Button *exit_button_ = nullptr;
    Fl_Output *score_output_ = nullptr;
    Fl_Output *selected_output_ = nullptr;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "eck"))
        return 0;

    ede_games_nls("eck", ECK_LOCALEDIR);

    fl_register_images();  // GIF/PNG/JPEG loaders for the board background

    MainWindow window;
    window.show();
    return Fl::run();
}
