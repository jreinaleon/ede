// SPDX-License-Identifier: GPL-2.0-or-later
// eColourKiller board widget (FLTK 1.4).

#ifndef ECK_BOARD_H
#define ECK_BOARD_H

#include <FL/Fl_Widget.H>
#include <FL/Enumerations.H>

#include <array>
#include <cstddef>
#include <functional>
#include <random>
#include <utility>
#include <vector>

class Fl_Shared_Image;

class Board final : public Fl_Widget {
public:
    using IntCallback = std::function<void(int)>;

    Board(int x, int y, int w, int h);
    ~Board() override;

    Board(const Board &) = delete;
    Board &operator=(const Board &) = delete;
    Board(Board &&) = delete;
    Board &operator=(Board &&) = delete;

    void new_game();

    [[nodiscard]] int score() const noexcept { return score_; }

    // Called with the new score after every change.
    void on_score_changed(IntCallback cb) { score_changed_ = std::move(cb); }
    // Called with the size of the group under the pointer (0 when none).
    void on_selection_changed(IntCallback cb) { selection_changed_ = std::move(cb); }

protected:
    void draw() override;
    int handle(int event) override;

private:
    struct Cell {
        Fl_Color colour = 0;   // 0 means an empty cell
        bool selected = false;
    };

    static constexpr int columns = 10;
    static constexpr int rows = 10;

    [[nodiscard]] bool in_range(int x, int y) const noexcept;
    [[nodiscard]] Cell &cell(int x, int y) noexcept;
    [[nodiscard]] const Cell &cell(int x, int y) const noexcept;
    [[nodiscard]] bool has_neighbour(int x, int y) const noexcept;

    int flood_select(int x, int y, bool select);
    int flood_delete(int x, int y);
    void select_at(int x, int y, bool select);
    void delete_at(int x, int y);
    void pack();
    void check_end();
    void clear_selection() noexcept;

    void notify_score();
    void notify_selection(int count);

    [[nodiscard]] std::pair<int, int> board_origin_and_cell(int &cell_w, int &cell_h) const;

    std::array<Cell, static_cast<std::size_t>(columns * rows)> cells_{};
    std::vector<Fl_Color> colours_;
    std::mt19937 rng_;
    int score_ = 0;

    // Mouse state
    int clicked_x_ = -1;
    int clicked_y_ = -1;
    int last_x_ = -1;
    int last_y_ = -1;
    Fl_Color last_colour_ = 0;

    Fl_Shared_Image *background_ = nullptr;

    IntCallback score_changed_;
    IntCallback selection_changed_;
};

#endif // ECK_BOARD_H
