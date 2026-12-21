// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eChess: the window and the board (FLTK 1.4). The pieces are drawn with polygons, so
// the game needs no image files and no particular font.

#include "Nls.h"
#include "chess.h"
#include "book.h"
#include "engine.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <random>
#include <span>
#include <string>
#include <vector>
#include "Version.h"

namespace {

constexpr int kSquare = 64;
constexpr int kLeft = 22;
constexpr int kTop = 8;
constexpr int kBoardSize = 8 * kSquare;
constexpr int kWidgetW = kLeft + kBoardSize + 8;
constexpr int kWidgetH = kTop + kBoardSize + 22;
constexpr int kBar = 74;
constexpr int kPanelW = 200;

struct Level {
    const char *name;
    int depth;
    int randomness;   // centipawns
};

constexpr std::array<Level, 4> kLevels{{
    {N_("Beginner"), 1, 100},
    {N_("Casual"), 2, 30},
    {N_("Club"), 4, 0},
    {N_("Strong"), 6, 0},
}};
// A safeguard: about two seconds of search at most, then the move of the last complete depth.
constexpr std::uint64_t kNodeLimit = 5000000;

const Fl_Color kLight = fl_rgb_color(240, 217, 181);
const Fl_Color kDark = fl_rgb_color(181, 136, 99);
const Fl_Color kWhitePiece = fl_rgb_color(252, 252, 252);
const Fl_Color kBlackPiece = fl_rgb_color(56, 56, 60);
const Fl_Color kOutline = fl_rgb_color(20, 20, 20);

struct Pt {
    double x;
    double y;
};

void polygon(std::span<const Pt> points, Fl_Color fill, Fl_Color line)
{
    fl_color(fill);
    fl_begin_complex_polygon();
    for (const Pt &p : points)
        fl_vertex(p.x, p.y);
    fl_end_complex_polygon();
    fl_color(line);
    fl_begin_loop();
    for (const Pt &p : points)
        fl_vertex(p.x, p.y);
    fl_end_loop();
}

std::vector<Pt> ellipse(double cx, double cy, double rx, double ry)
{
    std::vector<Pt> points;
    constexpr int kSteps = 28;
    for (int i = 0; i < kSteps; ++i) {
        const double a = 2.0 * std::numbers::pi * i / kSteps;
        points.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    return points;
}

// One piece in a square whose top left corner is (x, y). The shapes are drawn on a grid of 100
// by 100 that is scaled to the square.
void draw_piece(int piece, bool white, int x, int y, int size)
{
    const Fl_Color fill = white ? kWhitePiece : kBlackPiece;
    const Fl_Color line = kOutline;
    const Fl_Color detail = white ? kOutline : kWhitePiece;

    static constexpr std::array<Pt, 4> base{{{26, 90}, {74, 90}, {74, 80}, {26, 80}}};
    static constexpr std::array<Pt, 6> pawn_body{{{36, 80}, {40, 58}, {34, 52}, {66, 52}, {60, 58}, {64, 80}}};
    static constexpr std::array<Pt, 16> rook_body{{{32, 80}, {36, 44}, {32, 40}, {32, 22}, {40, 22}, {40, 30}, {46, 30}, {46, 22},
                                                  {54, 22}, {54, 30}, {60, 30}, {60, 22}, {68, 22}, {68, 40}, {64, 44}, {68, 80}}};
    static constexpr std::array<Pt, 6> bishop_body{{{34, 80}, {42, 62}, {40, 54}, {60, 54}, {58, 62}, {66, 80}}};
    static constexpr std::array<Pt, 13> knight_body{{{30, 80}, {32, 66}, {40, 54}, {30, 52}, {24, 46}, {26, 38}, {38, 26}, {40, 14},
                                                    {48, 22}, {58, 22}, {70, 34}, {74, 52}, {70, 80}}};
    static constexpr std::array<Pt, 9> queen_body{{{30, 80}, {26, 34}, {38, 52}, {42, 28}, {50, 50}, {58, 28}, {62, 52}, {74, 34}, {70, 80}}};
    static constexpr std::array<Pt, 8> king_body{{{32, 80}, {34, 56}, {30, 44}, {36, 36}, {64, 36}, {70, 44}, {66, 56}, {68, 80}}};
    static constexpr std::array<Pt, 12> cross{{{46, 8}, {54, 8}, {54, 17}, {63, 17}, {63, 25}, {54, 25}, {54, 36}, {46, 36}, {46, 25}, {37, 25}, {37, 17}, {46, 17}}};

    fl_push_matrix();
    fl_translate(x, y);
    fl_scale(size / 100.0);
    fl_line_style(FL_SOLID, 2);
    polygon(base, fill, line);
    switch (piece) {
    case chess::kPawn:
        polygon(pawn_body, fill, line);
        polygon(ellipse(50, 40, 12, 12), fill, line);
        break;
    case chess::kRook:
        polygon(rook_body, fill, line);
        break;
    case chess::kBishop:
        polygon(bishop_body, fill, line);
        polygon(ellipse(50, 38, 12, 17), fill, line);
        polygon(ellipse(50, 17, 4.5, 4.5), fill, line);
        fl_color(detail);
        fl_begin_line();
        fl_vertex(45, 40);
        fl_vertex(55, 28);
        fl_end_line();
        break;
    case chess::kKnight:
        polygon(knight_body, fill, line);
        polygon(ellipse(43, 34, 3, 3), detail, detail);
        break;
    case chess::kQueen:
        polygon(queen_body, fill, line);
        for (const Pt &p : std::array<Pt, 5>{{{26, 30}, {42, 24}, {58, 24}, {74, 30}, {50, 22}}})
            polygon(ellipse(p.x, p.y, 4.5, 4.5), fill, line);
        break;
    case chess::kKing:
        polygon(king_body, fill, line);
        polygon(cross, fill, line);
        break;
    default:
        break;
    }
    fl_line_style(FL_SOLID, 0);
    fl_pop_matrix();
}

// The board on the screen. It only shows what the window tells it and reports the square
// that was chosen, by the mouse or by the keyboard.
class BoardWidget final : public Fl_Widget {
public:
    BoardWidget(int x, int y, const chess::Game &game)
        : Fl_Widget(x, y, kWidgetW, kWidgetH),
          game_(game)
    {
        box(FL_NO_BOX);
    }

    void on_square(std::function<void(int)> callback) { chosen_ = std::move(callback); }
    void set_flipped(bool flipped) { flipped_ = flipped; redraw(); }
    [[nodiscard]] bool flipped() const noexcept { return flipped_; }
    void set_selected(int square, std::vector<int> targets)
    {
        selected_ = square;
        targets_ = std::move(targets);
        redraw();
    }
    void set_hint(int from, int to)
    {
        hint_from_ = from;
        hint_to_ = to;
        redraw();
    }

protected:
    void draw() override
    {
        const chess::Position &pos = game_.position();
        const int king_in_check = pos.in_check() ? pos.king_square(pos.side()) : -1;
        const bool has_last = game_.has_last();
        const chess::Move last = has_last ? game_.last() : chess::Move{};

        fl_rectf(x(), y(), w(), h(), fl_rgb_color(236, 236, 236));
        for (int row = 0; row < 8; ++row) {
            for (int col = 0; col < 8; ++col) {
                const int sq = square_at(col, row);
                const int sx = x() + kLeft + col * kSquare;
                const int sy = y() + kTop + row * kSquare;
                Fl_Color bg = ((chess::file_of(sq) + chess::rank_of(sq)) & 1) == 0 ? kDark : kLight;
                if (has_last && (sq == last.from || sq == last.to))
                    bg = fl_color_average(fl_rgb_color(120, 200, 140), bg, 0.55f);
                if (sq == selected_)
                    bg = fl_color_average(fl_rgb_color(250, 230, 60), bg, 0.7f);
                if (sq == king_in_check)
                    bg = fl_color_average(fl_rgb_color(230, 40, 40), bg, 0.7f);
                fl_rectf(sx, sy, kSquare, kSquare, bg);

                const chess::Cell c = pos.at(sq);
                if (c != 0)
                    draw_piece(c < 0 ? -c : c, c > 0, sx, sy, kSquare);
            }
        }
        draw_marks();
        draw_labels();
        draw_frame();
    }

    int handle(int event) override
    {
        switch (event) {
        case FL_FOCUS:
        case FL_UNFOCUS:
            redraw();
            return 1;
        case FL_PUSH: {
            Fl::focus(this);
            const int col = (Fl::event_x() - x() - kLeft);
            const int row = (Fl::event_y() - y() - kTop);
            if (col < 0 || row < 0 || col >= kBoardSize || row >= kBoardSize)
                return 1;
            cursor_ = square_at(col / kSquare, row / kSquare);
            if (chosen_)
                chosen_(cursor_);
            redraw();
            return 1;
        }
        case FL_KEYBOARD:
            return key(Fl::event_key());
        default:
            return 0;
        }
    }

private:
    // Screen column and row (0 is the top left) to a square, and back.
    [[nodiscard]] int square_at(int col, int row) const noexcept
    {
        return flipped_ ? chess::make_square(7 - col, row) : chess::make_square(col, 7 - row);
    }
    [[nodiscard]] int column_of(int sq) const noexcept { return flipped_ ? 7 - chess::file_of(sq) : chess::file_of(sq); }
    [[nodiscard]] int row_of(int sq) const noexcept { return flipped_ ? chess::rank_of(sq) : 7 - chess::rank_of(sq); }

    void draw_marks() const
    {
        // Where the selected piece can go: a dot, or a ring on a piece that would be taken.
        for (const int sq : targets_) {
            const int cx = x() + kLeft + column_of(sq) * kSquare + kSquare / 2;
            const int cy = y() + kTop + row_of(sq) * kSquare + kSquare / 2;
            fl_color(fl_rgb_color(40, 110, 60));
            if (game_.position().at(sq) != 0) {
                fl_line_style(FL_SOLID, 4);
                fl_arc(cx - 28, cy - 28, 57, 57, 0, 360);
                fl_line_style(FL_SOLID, 0);
            } else {
                fl_pie(cx - 8, cy - 8, 17, 17, 0, 360);
            }
        }
        if (hint_from_ >= 0) {
            fl_color(fl_rgb_color(30, 90, 220));
            fl_line_style(FL_SOLID, 4);
            for (const int sq : {hint_from_, hint_to_})
                fl_rect(x() + kLeft + column_of(sq) * kSquare + 2, y() + kTop + row_of(sq) * kSquare + 2, kSquare - 4, kSquare - 4);
            fl_line_style(FL_SOLID, 0);
        }
    }

    void draw_labels() const
    {
        fl_color(FL_BLACK);
        fl_font(FL_HELVETICA, 12);
        for (int i = 0; i < 8; ++i) {
            const char file[2] = {static_cast<char>('a' + (flipped_ ? 7 - i : i)), '\0'};
            const char rank[2] = {static_cast<char>('1' + (flipped_ ? i : 7 - i)), '\0'};
            fl_draw(file, x() + kLeft + i * kSquare, y() + kTop + kBoardSize + 2, kSquare, 16, FL_ALIGN_CENTER);
            fl_draw(rank, x(), y() + kTop + i * kSquare, kLeft - 2, kSquare, FL_ALIGN_CENTER);
        }
    }

    void draw_frame() const
    {
        fl_color(FL_BLACK);
        fl_line_style(FL_SOLID, 2);
        fl_rect(x() + kLeft - 1, y() + kTop - 1, kBoardSize + 2, kBoardSize + 2);
        if (Fl::focus() == this) {
            fl_color(fl_rgb_color(20, 60, 200));
            fl_line_style(FL_DASH, 3);
            fl_rect(x() + kLeft + column_of(cursor_) * kSquare + 3, y() + kTop + row_of(cursor_) * kSquare + 3, kSquare - 6, kSquare - 6);
        }
        fl_line_style(FL_SOLID, 0);
    }

    int key(int k)
    {
        int col = column_of(cursor_);
        int row = row_of(cursor_);
        switch (k) {
        case FL_Left: col = std::max(col - 1, 0); break;
        case FL_Right: col = std::min(col + 1, 7); break;
        case FL_Up: row = std::max(row - 1, 0); break;
        case FL_Down: row = std::min(row + 1, 7); break;
        case ' ':
        case FL_Enter:
        case FL_KP_Enter:
            if (chosen_)
                chosen_(cursor_);
            redraw();
            return 1;
        default:
            return 0;
        }
        cursor_ = square_at(col, row);
        redraw();
        return 1;
    }

    const chess::Game &game_;
    std::function<void(int)> chosen_;
    std::vector<int> targets_;
    int selected_ = -1;
    int hint_from_ = -1;
    int hint_to_ = -1;
    int cursor_ = 12;   // e2
    bool flipped_ = false;
};

class MainWindow final : public Fl_Double_Window {
public:
    MainWindow()
        : Fl_Double_Window(kWidgetW + kPanelW + 10, kBar + kWidgetH + 4, "eChess"),
          rng_(std::random_device{}())
    {
        constexpr int kWidth = kWidgetW + kPanelW + 10;
        size_range(kWidth, h(), kWidth, h());
        begin();

        auto *new_button = new Fl_Button(5, 5, 90, 30, _("New game"));
        undo_button_ = new Fl_Button(100, 5, 60, 30, _("Undo"));
        auto *hint_button = new Fl_Button(165, 5, 60, 30, _("Hint"));
        auto *flip_button = new Fl_Button(230, 5, 60, 30, _("Flip"));
        level_ = new Fl_Choice(295, 5, 100, 30);
        side_ = new Fl_Choice(400, 5, 100, 30);
        for (const Level &l : kLevels)
            level_->add(_(l.name));
        level_->value(1);
        side_->add(_("Play white"));
        side_->add(_("Play black"));
        side_->value(0);
        new_button->tooltip(_("Start a new game"));
        undo_button_->tooltip(_("Take back your last move and the reply"));
        hint_button->tooltip(_("Shows a good move"));
        flip_button->tooltip(_("Turn the board around"));
        level_->tooltip(_("How well the computer plays"));
        side_->tooltip(_("The side you play; a change starts a new game"));

        new_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(); }, this);
        undo_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->undo(); }, this);
        hint_button->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->hint(); }, this);
        flip_button->callback([](Fl_Widget *, void *d) {
            auto *self = static_cast<MainWindow *>(d);
            self->board_->set_flipped(!self->board_->flipped());
        }, this);
        side_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(); }, this);

        status_ = new Fl_Box(5, 40, kWidth - 10, 28);
        status_->box(FL_THIN_DOWN_BOX);
        status_->color(FL_WHITE);
        status_->labelcolor(FL_BLACK);
        status_->labelfont(FL_HELVETICA_BOLD);

        board_ = new BoardWidget(0, kBar, game_);
        board_->on_square([this](int sq) { square_chosen(sq); });

        moves_ = new Fl_Browser(kWidgetW + 5, kBar + 18, kPanelW, kWidgetH - 18);
        moves_->textfont(FL_COURIER);
        moves_->textsize(14);
        moves_->tooltip(_("Moves of the game"));
        auto *moves_label = new Fl_Box(kWidgetW + 5, kBar, kPanelW, 18, _("Moves"));
        moves_label->labelfont(FL_HELVETICA_BOLD);
        end();

        board_->set_flipped(false);
        sync();
        Fl::focus(board_);
    }

    ~MainWindow() override { Fl::remove_timeout(think, this); }

private:
    [[nodiscard]] chess::Colour player() const noexcept { return side_->value() == 0 ? chess::Colour::white : chess::Colour::black; }
    [[nodiscard]] bool players_turn() const
    {
        return game_.result() == chess::Result::playing && game_.position().side() == player();
    }

    void new_game()
    {
        Fl::remove_timeout(think, this);
        thinking_ = false;
        game_.new_game();
        clear_selection();
        board_->set_flipped(player() == chess::Colour::black);
        sync();
        schedule_reply();
        Fl::focus(board_);
    }

    void undo()
    {
        if (thinking_)
            return;
        clear_selection();
        // Back to the position where it is the player's turn.
        if (game_.undo() && game_.position().side() != player())
            game_.undo();
        sync();
        schedule_reply();
    }

    void hint()
    {
        if (!players_turn() || thinking_)
            return;
        const chess::Choice c = chess::choose(game_.position(), 4, kNodeLimit);
        if (!c.valid)
            return;
        board_->set_hint(c.move.from, c.move.to);
        message_ = _("Hint: ") + chess::to_san(game_.position(), c.move);
        status_->label(message_.c_str());
        status_->redraw();
    }

    void clear_selection()
    {
        selected_ = -1;
        board_->set_selected(-1, {});
        board_->set_hint(-1, -1);
    }

    void square_chosen(int sq)
    {
        if (!players_turn() || thinking_)
            return;
        board_->set_hint(-1, -1);
        const chess::Position &pos = game_.position();
        const chess::Cell cell = pos.at(sq);
        const bool own = cell != 0 && (cell > 0) == (player() == chess::Colour::white);

        if (selected_ >= 0) {
            std::vector<chess::Move> options;
            for (const chess::Move &m : pos.legal_moves()) {
                if (m.from == selected_ && m.to == sq)
                    options.push_back(m);
            }
            if (!options.empty()) {
                chess::Move chosen = options.front();
                if (chosen.promotion != 0 && !ask_promotion(options, chosen)) {
                    clear_selection();
                    return;
                }
                clear_selection();
                if (game_.play(chosen)) {
                    sync();
                    schedule_reply();
                }
                return;
            }
        }
        if (own && sq != selected_) {
            std::vector<int> targets;
            for (const chess::Move &m : pos.legal_moves()) {
                if (m.from == sq)
                    targets.push_back(m.to);
            }
            selected_ = sq;
            board_->set_selected(sq, std::move(targets));
        } else {
            clear_selection();
        }
    }

    // The player picks the piece a pawn becomes.
    static bool ask_promotion(const std::vector<chess::Move> &options, chess::Move &chosen)
    {
        static const Fl_Menu_Item items[] = {
            {_("Queen"), 0, nullptr, reinterpret_cast<void *>(static_cast<std::intptr_t>(chess::kQueen)), 0, 0, 0, 0, 0},
            {_("Rook"), 0, nullptr, reinterpret_cast<void *>(static_cast<std::intptr_t>(chess::kRook)), 0, 0, 0, 0, 0},
            {_("Bishop"), 0, nullptr, reinterpret_cast<void *>(static_cast<std::intptr_t>(chess::kBishop)), 0, 0, 0, 0, 0},
            {_("Knight"), 0, nullptr, reinterpret_cast<void *>(static_cast<std::intptr_t>(chess::kKnight)), 0, 0, 0, 0, 0},
            {nullptr, 0, nullptr, nullptr, 0, 0, 0, 0, 0}};
        const Fl_Menu_Item *item = items->popup(Fl::event_x(), Fl::event_y(), _("Promote to"));
        if (item == nullptr)
            return false;
        const int piece = static_cast<int>(reinterpret_cast<std::intptr_t>(item->user_data()));
        for (const chess::Move &m : options) {
            if (m.promotion == piece) {
                chosen = m;
                return true;
            }
        }
        return false;
    }

    void schedule_reply()
    {
        if (game_.result() != chess::Result::playing || players_turn())
            return;
        thinking_ = true;
        message_ = _("Thinking...");
        status_->label(message_.c_str());
        status_->redraw();
        Fl::add_timeout(0.1, think, this);
    }

    static void think(void *data)
    {
        auto *self = static_cast<MainWindow *>(data);
        const Level &level = kLevels[static_cast<std::size_t>(std::clamp(self->level_->value(), 0, static_cast<int>(kLevels.size()) - 1))];
        // From Casual up the computer follows the opening book while the game is in it.
        chess::Move book{};
        if (level.depth >= 2 && chess::book_move(self->game_, self->rng_, book)) {
            self->thinking_ = false;
            (void)self->game_.play(book);
            self->sync();
            return;
        }
        const chess::Choice c = chess::choose(self->game_.position(), level.depth, kNodeLimit, &self->rng_, level.randomness);
        self->thinking_ = false;
        if (c.valid)
            (void)self->game_.play(c.move);
        self->sync();
    }

    void sync()
    {
        moves_->clear();
        for (std::size_t i = 0; i < game_.plies(); i += 2) {
            std::string line = std::to_string(i / 2 + 1) + ". " + game_.san_at(i);
            if (i + 1 < game_.plies())
                line += " " + game_.san_at(i + 1);
            moves_->add(line.c_str());
        }
        moves_->bottomline(moves_->size());
        undo_button_->activate();
        if (game_.plies() == 0)
            undo_button_->deactivate();

        const chess::Result result = game_.result();
        const bool white_player = player() == chess::Colour::white;
        switch (result) {
        case chess::Result::playing:
            message_ = game_.position().side() == player() ? _("Your move") : _("Computer's move");
            if (game_.position().in_check())
                message_ += _(" - check!");
            break;
        case chess::Result::white_wins:
            message_ = white_player ? _("Checkmate - you win!") : _("Checkmate - you lose");
            break;
        case chess::Result::black_wins:
            message_ = white_player ? _("Checkmate - you lose") : _("Checkmate - you win!");
            break;
        case chess::Result::stalemate:
            message_ = _("Stalemate - draw");
            break;
        case chess::Result::repetition:
            message_ = _("Draw by threefold repetition");
            break;
        case chess::Result::fifty_moves:
            message_ = _("Draw by the fifty-move rule");
            break;
        case chess::Result::insufficient_material:
            message_ = _("Draw: not enough pieces to mate");
            break;
        }
        status_->label(message_.c_str());
        status_->redraw();
        board_->redraw();
    }

    chess::Game game_;
    std::mt19937 rng_;
    Fl_Button *undo_button_ = nullptr;
    Fl_Choice *level_ = nullptr;
    Fl_Choice *side_ = nullptr;
    Fl_Box *status_ = nullptr;
    BoardWidget *board_ = nullptr;
    Fl_Browser *moves_ = nullptr;
    std::string message_;
    int selected_ = -1;
    bool thinking_ = false;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "echess"))
        return 0;

    ede_games_nls("echess", ECHESS_LOCALEDIR);

    MainWindow window;
    window.xclass("echess");
    window.show(argc, argv);
    return Fl::run();
}
