// SPDX-License-Identifier: GPL-2.0-or-later
// eCasino: the card game window, the card table and the score boxes (FLTK 1.4).

#include "cards.h"
#include "casino.h"
#include "solitaire_window.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Help_Dialog.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <libintl.h>
#include <array>
#include <chrono>
#include <deque>
#include <clocale>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include "Version.h"

#ifndef EDE_GAMES_DATA_DIR
#define EDE_GAMES_DATA_DIR "/usr/local/share/ede-games/ecasino"
#endif

#ifndef ECASINO_LOCALEDIR
#define ECASINO_LOCALEDIR "/usr/local/share/locale"
#endif

namespace {

using ecasino::Images;
using ecasino::image_index;
using ecasino::kCardH;
using ecasino::kCardW;
using casino::kComputer;
using casino::kPlayer;

constexpr int kCardStep = 80;
constexpr int kMargin = 10;
constexpr int kTableTop = 48;
constexpr int kBottomRow = 36;   // height of the score boxes row, from the bottom
constexpr int kPanelW = 149;

const char *tr(const char *text)
{
    return gettext(text);
}

// Shows a message whose text comes from the translation catalogue, so the
// format is not a string literal here.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-security"
void show_alert(const char *text)
{
    fl_alert("%s", text);
}

void show_result(const char *format, int computer, int player)
{
    fl_message(format, computer, player);
}
#pragma GCC diagnostic pop

struct Layout {
    int mine_x = 0;
    int mine_y = 0;
    int your_x = 0;
    int your_y = 0;
    int desk_x = 0;
    int desk_y = 0;
    int desk_lim = 0;
};

Layout layout_for(int w, int h)
{
    Layout l;
    l.mine_x = (w - 3 * kCardStep) / 2;
    l.mine_y = 4;
    l.your_x = l.mine_x;
    l.your_y = h - kCardH - 4;
    l.desk_x = kMargin;
    l.desk_y = (h - kCardH) / 2;
    l.desk_lim = (w - 4) / kCardStep;
    return l;
}

// Distance between cards on the table: spread out when there are too many.
int desk_step(std::size_t count, int w, int lim)
{
    if (count > 1 && static_cast<int>(count) > lim)
        return (w - 2 * kMargin - kCardW) / static_cast<int>(count - 1);
    return kCardStep;
}

// The table: both hands and the cards on the table. Drawn with the card
// widgets of the original game, and it takes the clicks.
class Table final : public Fl_Widget {
public:
    Table(int x, int y, int w, int h, casino::Game &game, const Images &images)
        : Fl_Widget(x, y, w, h, tr("Click 'New Game' to start !")),
          game_(game),
          images_(images)
    {
        box(FL_DOWN_BOX);
        color(fl_rgb_color(0x10, 0x60, 0x30));
        labelcolor(FL_WHITE);
        labelsize(28);
        align(FL_ALIGN_WRAP | FL_ALIGN_CENTER);
    }

protected:
    void draw() override
    {
        draw_box();
        if (!game_.started()) {
            draw_label();
            return;
        }
        const int ix = x() + Fl::box_dx(box());
        const int iy = y() + Fl::box_dy(box());
        const int iw = w() - Fl::box_dw(box());
        const int ih = h() - Fl::box_dh(box());
        const Layout l = layout_for(iw, ih);

        fl_push_clip(ix, iy, iw, ih);
        const casino::Pile &mine = game_.computer_hand();
        for (std::size_t i = 0; i < mine.size(); ++i) {
            const bool sel = mine.sel[i];
            draw_card(ix + l.mine_x + static_cast<int>(i) * kCardStep, iy + l.mine_y,
                      sel ? mine.card[i] : -1, sel);
        }
        const casino::Pile &your = game_.player_hand();
        for (std::size_t i = 0; i < your.size(); ++i)
            draw_card(ix + l.your_x + static_cast<int>(i) * kCardStep, iy + l.your_y,
                      your.card[i], your.sel[i]);

        const casino::Pile &desk = game_.desk();
        const int step = desk_step(desk.size(), iw, l.desk_lim);
        for (std::size_t i = 0; i < desk.size(); ++i)
            draw_card(ix + l.desk_x + static_cast<int>(i) * step, iy + l.desk_y,
                      desk.card[i], desk.sel[i]);
        fl_pop_clip();
    }

    int handle(int event) override
    {
        if (event != FL_PUSH)
            return 0;
        if (!game_.started()) {
            game_.new_game();
            redraw();
            return 1;
        }
        const int ix = x() + Fl::box_dx(box());
        const int iy = y() + Fl::box_dy(box());
        const int iw = w() - Fl::box_dw(box());
        const int ih = h() - Fl::box_dh(box());
        const int mx = Fl::event_x() - ix;
        const int my = Fl::event_y() - iy;
        const Layout l = layout_for(iw, ih);

        if (my >= l.desk_y && my < l.desk_y + kCardH) {
            const std::size_t n = game_.desk().size();
            const int step = desk_step(n, iw, l.desk_lim);
            for (std::size_t i = n; i-- > 0;) {
                const int left = l.desk_x + static_cast<int>(i) * step;
                if (mx >= left && mx < left + kCardW) {
                    game_.toggle_desk(i);
                    break;
                }
            }
        } else if (my >= l.your_y && my < l.your_y + kCardH) {
            const std::size_t n = game_.player_hand().size();
            for (std::size_t i = 0; i < n; ++i) {
                const int left = l.your_x + static_cast<int>(i) * kCardStep;
                if (mx >= left && mx < left + kCardW) {
                    game_.toggle_hand(i);
                    break;
                }
            }
        }
        return 1;
    }

private:
    void draw_card(int X, int Y, int card, bool sel) const
    {
        if (sel) {
            fl_color(FL_BLACK);
            fl_rectf(X - 4, Y - 4, kCardW + 8, kCardH + 8);
        }
        Fl_Image *img = card < 0 ? images_.deck : images_.cards[static_cast<std::size_t>(image_index(card))];
        if (img != nullptr)
            img->draw(X, Y);
    }

    casino::Game &game_;
    const Images &images_;
};

class MainWindow final : public Fl_Double_Window, public casino::Listener {
public:
    explicit MainWindow(const Images &images)
        : Fl_Double_Window(540, 434, tr("ecasino")),
          game_(*this),
          images_(images)
    {
        size_range(480, 400);
        begin();

        auto *new_button = new Fl_Button(5, 5, 100, 35, tr("New game"));
        auto *hint_button = new Fl_Button(105, 5, 100, 35, tr("Hint"));
        auto *help_button = new Fl_Button(205, 5, 100, 35, tr("Help"));
        auto *exit_button = new Fl_Button(305, 5, 100, 35, tr("Exit"));
        auto *solitaire_button = new Fl_Button(405, 5, 100, 35, tr("Solitaire"));
        for (Fl_Button *b : {new_button, hint_button, help_button, exit_button, solitaire_button}) {
            b->box(FL_UP_BOX);
            b->labelsize(18);
        }
        new_button->tooltip(tr("Start new game"));
        hint_button->tooltip(tr("Gives hint about next move"));
        help_button->tooltip(tr("ECasino help documentation"));
        exit_button->tooltip(tr("Exit ECasino"));
        solitaire_button->tooltip(tr("Play solitaire instead"));
        new_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(); }, this);
        hint_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->hint(); }, this);
        help_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->help(); }, this);
        exit_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->leave(ecasino::Next::quit); }, this);
        solitaire_button->callback([](Fl_Widget *, void *d) {
            static_cast<MainWindow *>(d)->leave(ecasino::Next::solitaire);
        }, this);

        table_ = new Table(1, kTableTop, 100, 100, game_, images_);

        for (std::size_t i = 0; i < boxes_.size(); ++i) {
            boxes_[i] = new Fl_Box(0, 0, 0, 0, box_label(i));
            boxes_[i]->box(FL_THIN_UP_BOX);
            boxes_[i]->labelsize(20);
            boxes_[i]->labelfont(FL_HELVETICA_BOLD);
            boxes_[i]->color(FL_GRAY);
        }
        progress_ = new Fl_Progress(0, 0, 0, 0);
        progress_->box(FL_THIN_UP_BOX);
        progress_->maximum(100);

        me_out_ = new Fl_Output(0, 0, 0, 0, tr("Me:"));
        you_out_ = new Fl_Output(0, 0, 0, 0, tr("You:"));
        for (Fl_Output *o : {me_out_, you_out_}) {
            o->align(FL_ALIGN_TOP);
            o->labelsize(20);
            o->textsize(20);
            o->color(FL_WHITE);
        }
        me_out_->tooltip(tr("My score"));
        you_out_->tooltip(tr("Your score"));

        score_board_ = new Fl_Browser(0, 0, 0, 0);
        score_board_->textsize(20);
        score_board_->tooltip(tr("Score board"));
        static const int column_widths[] = {74, 74, 0};
        score_board_->column_widths(column_widths);

        get_button_ = new Fl_Button(0, 0, 0, 0, tr("Get"));
        drop_button_ = new Fl_Button(0, 0, 0, 0, tr("Drop"));
        for (Fl_Button *b : {get_button_, drop_button_}) {
            b->box(FL_UP_BOX);
            b->labelsize(18);
        }
        get_button_->tooltip(tr("Get selected cards"));
        drop_button_->tooltip(tr("Drop selected card"));
        get_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->get(); }, this);
        drop_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->drop(); }, this);

        end();
        layout();
        changed();
    }

    // What the program does when this window closes.
    [[nodiscard]] ecasino::Next next() const noexcept { return next_; }

    void resize(int x, int y, int w, int h) override
    {
        Fl_Double_Window::resize(x, y, w, h);
        layout();
    }

    // casino::Listener
    void changed() override
    {
        table_->redraw();
        progress_->value(static_cast<float>(game_.dealt_percent()));
        for (std::size_t i = 0; i < boxes_.size(); ++i) {
            boxes_[i]->color(game_.box_on(i) ? FL_RED : FL_GRAY);
            boxes_[i]->redraw();
        }
        me_out_->value(std::to_string(game_.round_score(kComputer)).c_str());
        you_out_->value(std::to_string(game_.round_score(kPlayer)).c_str());
        me_out_->labelcolor(game_.player() == kComputer ? FL_GREEN : FL_BLACK);
        you_out_->labelcolor(game_.player() == kPlayer ? FL_GREEN : FL_BLACK);
        me_out_->redraw();
        you_out_->redraw();
    }

    void pause(int milliseconds) override
    {
        table_->redraw();
        for (int n = 0; n < milliseconds / 10; ++n) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            Fl::check();
        }
    }

    void round_over(int computer, int player, int total_computer, int total_player) override
    {
        if (computer > player)
            show_result(tr("I won ! (%d:%d)"), computer, player);
        else if (computer < player)
            show_result(tr("You won ! (%d:%d)"), computer, player);
        else
            show_result(tr("Equality ! (%d:%d)"), computer, player);

        char row[64];
        std::snprintf(row, sizeof row, "%4d \t %4d", total_computer, total_player);
        score_board_->add(row);
    }

private:
    static const char *box_label(std::size_t i)
    {
        static const char *const labels[] = {"A", "A", "A", "A", "10", "2"};
        return labels[i % 6];
    }

    void layout()
    {
        const int w = this->w();
        const int h = this->h();
        const int table_w = w - kPanelW - 3;
        const int panel_x = w - kPanelW - 1;
        table_->resize(1, kTableTop, table_w, h - kTableTop - kBottomRow - 4);

        const int top = kTableTop + 1;
        me_out_->resize(panel_x, top + 20, 74, 25);
        you_out_->resize(panel_x + 74, top + 20, 75, 25);
        score_board_->resize(panel_x, top + 65, kPanelW, h - top - 65 - 90);
        get_button_->resize(panel_x, h - 86, 74, 46);
        drop_button_->resize(panel_x + 74, h - 86, 75, 46);

        static const int widths[] = {35, 35, 35, 35, 40, 40};
        int left = 1;
        for (std::size_t i = 0; i < 6; ++i) {
            boxes_[i]->resize(left, h - kBottomRow, widths[i], 35);
            left += widths[i];
        }
        int right = w - 1;
        for (std::size_t k = 0; k < 6; ++k) {
            const int x = right - widths[k];
            boxes_[6 + k]->resize(x, h - kBottomRow, widths[k], 35);
            right = x;
        }
        progress_->resize(left + 4, h - kBottomRow, right - left - 8, 35);
    }

    // The help window would keep the program running after this one closes.
    void leave(ecasino::Next next)
    {
        if (game_.busy())
            return;
        next_ = next;
        help_dialog_.reset();
        hide();
    }

    void new_game()
    {
        if (game_.busy())
            return;
        score_board_->clear();
        static const int column_widths[] = {74, 74, 0};
        score_board_->column_widths(column_widths);
        game_.new_game();
    }

    void hint()
    {
        game_.hint();
    }

    void get()
    {
        switch (game_.take()) {
        case casino::Take::ok:
        case casino::Take::not_your_turn:
            break;
        case casino::Take::too_big:
            show_alert(tr("The maximum sum is 13!"));
            break;
        case casino::Take::no_hand_card:
            show_alert(tr("Please choose at least one card from you!"));
            break;
        case casino::Take::no_desk_card:
            show_alert(tr("Please choose at least one card from the desk!"));
            break;
        case casino::Take::bad_sum:
            show_alert(tr("Invalid sum !"));
            break;
        case casino::Take::cannot:
            show_alert(tr("You can't do that !"));
            break;
        case casino::Take::two_steps:
            show_alert(tr("You can do this only in two steps!"));
            break;
        }
    }

    void drop()
    {
        if (game_.drop() == casino::Drop::not_one_card)
            show_alert(tr("You have to select exactly one card to drop!"));
    }

    void help()
    {
        if (!help_dialog_)
            help_dialog_ = std::make_unique<Fl_Help_Dialog>();
        help_dialog_->load((std::string(EDE_GAMES_DATA_DIR) + "/help/help.htm").c_str());
        help_dialog_->show();
    }

    casino::Game game_;
    const Images &images_;
    Table *table_ = nullptr;
    std::array<Fl_Box *, 12> boxes_{};
    Fl_Progress *progress_ = nullptr;
    Fl_Output *me_out_ = nullptr;
    Fl_Output *you_out_ = nullptr;
    Fl_Browser *score_board_ = nullptr;
    Fl_Button *get_button_ = nullptr;
    Fl_Button *drop_button_ = nullptr;
    std::unique_ptr<Fl_Help_Dialog> help_dialog_;
    ecasino::Next next_ = ecasino::Next::quit;
};

// The first window: which game to play. Closing it quits.
class Chooser : public Fl_Window {
public:
    Chooser() : Fl_Window(300, 150, "eCasino")
    {
        label_ = new Fl_Box(10, 10, 280, 30, tr("What would you like to play?"));
        label_->labelfont(FL_HELVETICA_BOLD);
        add_button(tr("Casino"), 10, ecasino::Next::casino);
        add_button(tr("Solitaire"), 110, ecasino::Next::solitaire);
        add_button(tr("Quit"), 210, ecasino::Next::quit);
        end();
        callback(close_cb, this);
        xclass("ecasino");
    }

    [[nodiscard]] ecasino::Next choice() const noexcept { return choice_; }

private:
    void add_button(const char *text, int x, ecasino::Next what)
    {
        auto *b = new Fl_Button(x, 60, 80, 40, text);
        picks_.push_back({this, what});
        buttons_.push_back(b);
        b->callback(pick_cb, &picks_.back());
    }

    static void pick_cb(Fl_Widget *w, void *data)
    {
        (void)w;
        auto *pick = static_cast<Pick *>(data);
        pick->self->choice_ = pick->what;
        pick->self->hide();
    }

    static void close_cb(Fl_Widget *, void *data)
    {
        auto *self = static_cast<Chooser *>(data);
        self->choice_ = ecasino::Next::quit;
        self->hide();
    }

    struct Pick {
        Chooser *self;
        ecasino::Next what;
    };

    Fl_Box *label_ = nullptr;
    std::vector<Fl_Button *> buttons_;
    std::deque<Pick> picks_;   // a deque: the buttons point at its elements
    ecasino::Next choice_ = ecasino::Next::quit;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "ecasino"))
        return 0;

    setlocale(LC_ALL, "");
    bindtextdomain("ecasino", ECASINO_LOCALEDIR);
    bind_textdomain_codeset("ecasino", "UTF-8");
    textdomain("ecasino");
    fl_register_images();

    Images images;
    if (!images.load(std::string(EDE_GAMES_DATA_DIR) + "/cards")) {
        show_alert(tr("Error loading cards!"));
        return 1;
    }

    // One window at a time: the buttons "Solitaire" and "Casino" close one and open the other.
    bool first = true;
    ecasino::Next next;
    {
        Chooser chooser;
        chooser.show(argc, argv);
        first = false;
        while (chooser.shown())
            Fl::wait(0.1);
        next = chooser.choice();
    }
    while (next != ecasino::Next::quit) {
        if (next == ecasino::Next::casino) {
            MainWindow window(images);
            window.xclass("ecasino");
            if (first)
                window.show(argc, argv);
            else
                window.show();
            first = false;
            Fl::run();
            next = window.next();
        } else {
            ecasino::SolitaireWindow window(images);
            window.xclass("ecasino");
            if (first)
                window.show(argc, argv);
            else
                window.show();
            first = false;
            Fl::run();
            next = window.next();
        }
    }
    return 0;
}
