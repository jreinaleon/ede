// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eChess rules: the position, the legal moves, the notation and the game with its
// history. No FLTK, so it can be tested alone.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace chess {

inline constexpr int kSquares = 64;

enum class Colour : std::uint8_t { white, black };

constexpr Colour opposite(Colour c) noexcept { return c == Colour::white ? Colour::black : Colour::white; }

// Pieces. A cell of the board holds the piece for white and its negative for black.
inline constexpr int kNone = 0;
inline constexpr int kPawn = 1;
inline constexpr int kKnight = 2;
inline constexpr int kBishop = 3;
inline constexpr int kRook = 4;
inline constexpr int kQueen = 5;
inline constexpr int kKing = 6;

using Cell = std::int8_t;

// Squares are numbered rank * 8 + file; a1 is 0, h1 is 7 and h8 is 63.
constexpr int file_of(int square) noexcept { return square & 7; }
constexpr int rank_of(int square) noexcept { return square >> 3; }
constexpr int make_square(int file, int rank) noexcept { return rank * 8 + file; }

struct Move {
    std::uint8_t from = 0;
    std::uint8_t to = 0;
    std::uint8_t promotion = 0;   // kKnight to kQueen, or 0

    friend constexpr bool operator==(const Move &a, const Move &b) noexcept
    {
        return a.from == b.from && a.to == b.to && a.promotion == b.promotion;
    }
};

struct MoveList {
    std::array<Move, 256> moves{};
    int count = 0;

    void add(int from, int to, int promotion = 0) noexcept
    {
        moves[static_cast<std::size_t>(count++)] = {static_cast<std::uint8_t>(from), static_cast<std::uint8_t>(to),
                                                    static_cast<std::uint8_t>(promotion)};
    }
    [[nodiscard]] const Move *begin() const noexcept { return moves.data(); }
    [[nodiscard]] const Move *end() const noexcept { return moves.data() + count; }
};

enum class Status { playing, checkmate, stalemate, fifty_moves, insufficient_material };

class Position {
public:
    static constexpr int kWhiteKingside = 1;
    static constexpr int kWhiteQueenside = 2;
    static constexpr int kBlackKingside = 4;
    static constexpr int kBlackQueenside = 8;

    [[nodiscard]] static Position start();
    // False (and `out` unchanged) if the text is not a usable position.
    [[nodiscard]] static bool from_fen(const std::string &fen, Position &out);
    [[nodiscard]] std::string fen() const;
    // The pieces, the side to move, the castling rights and the en passant square that
    // can really be used: what decides whether a position repeats.
    [[nodiscard]] std::string key() const;

    [[nodiscard]] Colour side() const noexcept { return side_; }
    [[nodiscard]] Cell at(int square) const noexcept { return square >= 0 && square < kSquares ? board_[static_cast<std::size_t>(square)] : Cell{0}; }
    [[nodiscard]] int halfmove_clock() const noexcept { return halfmove_; }
    [[nodiscard]] int fullmove() const noexcept { return fullmove_; }
    [[nodiscard]] int king_square(Colour c) const noexcept { return king_[c == Colour::white ? 0 : 1]; }
    [[nodiscard]] int en_passant() const noexcept { return en_passant_; }
    [[nodiscard]] int castling() const noexcept { return castling_; }

    [[nodiscard]] bool attacked(int square, Colour by) const noexcept;
    [[nodiscard]] bool in_check() const noexcept { return attacked(king_square(side_), opposite(side_)); }

    // Moves that follow the movement of the pieces, possibly leaving the king in check.
    void pseudo_moves(MoveList &out, bool captures_only) const noexcept;
    [[nodiscard]] MoveList legal_moves() const noexcept;
    [[nodiscard]] bool is_legal(Move m) const noexcept;
    // The position after a move that is known to be legal (see is_legal).
    [[nodiscard]] Position after(Move m) const noexcept;
    // True if the pseudo-legal move leaves the own king safe.
    [[nodiscard]] bool leaves_king_safe(Move m) const noexcept;

    [[nodiscard]] Status status() const noexcept;
    [[nodiscard]] std::uint64_t perft(int depth) const noexcept;

private:
    void add_pawn_moves(MoveList &out, int from, bool captures_only) const noexcept;

    std::array<Cell, kSquares> board_{};
    Colour side_ = Colour::white;
    int castling_ = 0;
    int en_passant_ = -1;
    int halfmove_ = 0;
    int fullmove_ = 1;
    std::array<int, 2> king_{4, 60};
};

// "e2e4", "e7e8q": false if the text is not a move of this position.
[[nodiscard]] bool parse_move(const Position &pos, const std::string &text, Move &out);
[[nodiscard]] std::string move_text(Move m);
// Algebraic notation ("Nf3", "exd5", "O-O", "e8=Q+") of a legal move.
[[nodiscard]] std::string to_san(const Position &pos, Move m);

enum class Result { playing, white_wins, black_wins, stalemate, repetition, fifty_moves, insufficient_material };

// A game: the positions so far, so a move can be taken back and a repetition found.
class Game {
public:
    Game();

    void new_game();
    [[nodiscard]] bool load(const std::string &fen);
    // False if the move is not legal or the game is over.
    bool play(Move m);
    bool undo();

    [[nodiscard]] const Position &position() const noexcept { return positions_.back(); }
    [[nodiscard]] std::size_t plies() const noexcept { return moves_.size(); }
    [[nodiscard]] Move move_at(std::size_t ply) const { return moves_.at(ply); }
    [[nodiscard]] const std::string &san_at(std::size_t ply) const { return san_.at(ply); }
    [[nodiscard]] bool has_last() const noexcept { return !moves_.empty(); }
    [[nodiscard]] Move last() const { return moves_.back(); }
    [[nodiscard]] Result result() const noexcept;

private:
    std::vector<Position> positions_;
    std::vector<Move> moves_;
    std::vector<std::string> san_;
};

} // namespace chess
