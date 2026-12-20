// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "chess.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace chess {

namespace {

constexpr std::array<std::array<int, 2>, 8> kKnightSteps{{{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}}};
constexpr std::array<std::array<int, 2>, 8> kKingSteps{{{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};
constexpr std::array<std::array<int, 2>, 4> kDiagonals{{{1, 1}, {-1, 1}, {-1, -1}, {1, -1}}};
constexpr std::array<std::array<int, 2>, 4> kStraights{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};

constexpr bool on_board(int file, int rank) noexcept { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }
constexpr int sign_of(Colour c) noexcept { return c == Colour::white ? 1 : -1; }
constexpr int side_index(Colour c) noexcept { return c == Colour::white ? 0 : 1; }
constexpr int piece_of(Cell c) noexcept { return c < 0 ? -c : c; }

char file_letter(int square) { return static_cast<char>('a' + file_of(square)); }
char rank_digit(int square) { return static_cast<char>('1' + rank_of(square)); }

std::string square_name(int square)
{
    return std::string{file_letter(square), rank_digit(square)};
}

char piece_letter(int piece)
{
    constexpr char kLetters[] = ".pnbrqk";
    return kLetters[piece];
}

int piece_from_letter(char letter)
{
    switch (std::tolower(static_cast<unsigned char>(letter))) {
    case 'p': return kPawn;
    case 'n': return kKnight;
    case 'b': return kBishop;
    case 'r': return kRook;
    case 'q': return kQueen;
    case 'k': return kKing;
    default: return 0;
    }
}

bool parse_square(char file, char rank, int &square)
{
    if (file < 'a' || file > 'h' || rank < '1' || rank > '8')
        return false;
    square = make_square(file - 'a', rank - '1');
    return true;
}

constexpr const char *kStartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

} // namespace

Position Position::start()
{
    Position p;
    (void)from_fen(kStartFen, p);
    return p;
}

bool Position::from_fen(const std::string &fen, Position &out)
{
    std::istringstream in(fen);
    std::string placement;
    std::string side;
    std::string castle = "-";
    std::string ep = "-";
    int half = 0;
    int full = 1;
    if (!(in >> placement >> side))
        return false;
    if (in >> castle) {
        if (!(in >> ep))
            ep = "-";
        if (!(in >> half))
            half = 0;
        if (!(in >> full))
            full = 1;
    }

    Position p;
    p.board_.fill(0);
    int file = 0;
    int rank = 7;
    int kings[2] = {0, 0};
    for (const char ch : placement) {
        if (ch == '/') {
            if (file != 8 || rank == 0)
                return false;
            --rank;
            file = 0;
        } else if (ch >= '1' && ch <= '8') {
            file += ch - '0';
            if (file > 8)
                return false;
        } else {
            const int piece = piece_from_letter(ch);
            if (piece == 0 || file >= 8)
                return false;
            if (piece == kPawn && (rank == 0 || rank == 7))
                return false;
            const bool white = std::isupper(static_cast<unsigned char>(ch)) != 0;
            const int sq = make_square(file, rank);
            p.board_[static_cast<std::size_t>(sq)] = static_cast<Cell>(white ? piece : -piece);
            if (piece == kKing) {
                ++kings[white ? 0 : 1];
                p.king_[white ? 0 : 1] = sq;
            }
            ++file;
        }
    }
    if (rank != 0 || file != 8 || kings[0] != 1 || kings[1] != 1)
        return false;

    if (side == "w")
        p.side_ = Colour::white;
    else if (side == "b")
        p.side_ = Colour::black;
    else
        return false;

    if (castle != "-") {
        for (const char ch : castle) {
            switch (ch) {
            case 'K': p.castling_ |= kWhiteKingside; break;
            case 'Q': p.castling_ |= kWhiteQueenside; break;
            case 'k': p.castling_ |= kBlackKingside; break;
            case 'q': p.castling_ |= kBlackQueenside; break;
            default: return false;
            }
        }
    }
    // A right only counts while the king and the rook are on their squares.
    const auto home = [&](int square, int piece) { return p.at(square) == piece; };
    if (!home(4, kKing)) p.castling_ &= ~(kWhiteKingside | kWhiteQueenside);
    if (!home(60, -kKing)) p.castling_ &= ~(kBlackKingside | kBlackQueenside);
    if (!home(7, kRook)) p.castling_ &= ~kWhiteKingside;
    if (!home(0, kRook)) p.castling_ &= ~kWhiteQueenside;
    if (!home(63, -kRook)) p.castling_ &= ~kBlackKingside;
    if (!home(56, -kRook)) p.castling_ &= ~kBlackQueenside;

    if (ep != "-") {
        int sq = 0;
        if (ep.size() != 2 || !parse_square(ep[0], ep[1], sq))
            return false;
        if (rank_of(sq) != (p.side_ == Colour::white ? 5 : 2))
            return false;
        p.en_passant_ = sq;
    }
    p.halfmove_ = std::clamp(half, 0, 1000);
    p.fullmove_ = std::clamp(full, 1, 10000);

    // The side that just moved cannot have left its king attacked.
    if (p.attacked(p.king_square(opposite(p.side_)), p.side_))
        return false;
    out = p;
    return true;
}

std::string Position::fen() const
{
    std::string s;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const Cell c = board_[static_cast<std::size_t>(make_square(file, rank))];
            if (c == 0) {
                ++empty;
                continue;
            }
            if (empty > 0) {
                s += static_cast<char>('0' + empty);
                empty = 0;
            }
            const char letter = piece_letter(piece_of(c));
            s += c > 0 ? static_cast<char>(std::toupper(static_cast<unsigned char>(letter))) : letter;
        }
        if (empty > 0)
            s += static_cast<char>('0' + empty);
        if (rank > 0)
            s += '/';
    }
    s += side_ == Colour::white ? " w " : " b ";
    if (castling_ == 0) {
        s += '-';
    } else {
        if ((castling_ & kWhiteKingside) != 0) s += 'K';
        if ((castling_ & kWhiteQueenside) != 0) s += 'Q';
        if ((castling_ & kBlackKingside) != 0) s += 'k';
        if ((castling_ & kBlackQueenside) != 0) s += 'q';
    }
    s += ' ';
    s += en_passant_ >= 0 ? square_name(en_passant_) : "-";
    s += ' ' + std::to_string(halfmove_) + ' ' + std::to_string(fullmove_);
    return s;
}

std::string Position::key() const
{
    std::string s = fen();
    // Drop the two counters, and keep the en passant square only if a pawn can take.
    for (int i = 0; i < 2; ++i)
        s.erase(s.find_last_of(' '));
    if (en_passant_ >= 0) {
        const int pawn_rank = side_ == Colour::white ? 4 : 3;
        const Cell own_pawn = static_cast<Cell>(sign_of(side_) * kPawn);
        bool usable = false;
        for (const int df : {-1, 1}) {
            const int f = file_of(en_passant_) + df;
            if (f >= 0 && f < 8 && at(make_square(f, pawn_rank)) == own_pawn)
                usable = true;
        }
        if (!usable) {
            s.erase(s.find_last_of(' '));
            s += " -";
        }
    }
    return s;
}

bool Position::attacked(int square, Colour by) const noexcept
{
    const int file = file_of(square);
    const int rank = rank_of(square);
    const int sign = sign_of(by);

    // A pawn of `by` attacks diagonally forward, so it stands one rank behind the square.
    const int pawn_rank = rank - sign;
    for (const int df : {-1, 1}) {
        if (on_board(file + df, pawn_rank) && at(make_square(file + df, pawn_rank)) == sign * kPawn)
            return true;
    }
    for (const auto &step : kKnightSteps) {
        if (on_board(file + step[0], rank + step[1]) && at(make_square(file + step[0], rank + step[1])) == sign * kKnight)
            return true;
    }
    for (const auto &step : kKingSteps) {
        if (on_board(file + step[0], rank + step[1]) && at(make_square(file + step[0], rank + step[1])) == sign * kKing)
            return true;
    }
    const auto slider = [&](const auto &directions, int piece) {
        for (const auto &d : directions) {
            int f = file + d[0];
            int r = rank + d[1];
            while (on_board(f, r)) {
                const Cell c = at(make_square(f, r));
                if (c != 0) {
                    if (c == sign * piece || c == sign * kQueen)
                        return true;
                    break;
                }
                f += d[0];
                r += d[1];
            }
        }
        return false;
    };
    return slider(kDiagonals, kBishop) || slider(kStraights, kRook);
}

void Position::add_pawn_moves(MoveList &out, int from, bool captures_only) const noexcept
{
    const int sign = sign_of(side_);
    const int file = file_of(from);
    const int rank = rank_of(from);
    const int start_rank = side_ == Colour::white ? 1 : 6;
    const int last_rank = side_ == Colour::white ? 7 : 0;
    const int next = rank + sign;
    if (next < 0 || next > 7)
        return;

    const auto add = [&](int to) {
        if (rank_of(to) == last_rank) {
            for (const int piece : {kQueen, kRook, kBishop, kKnight})
                out.add(from, to, piece);
        } else {
            out.add(from, to);
        }
    };

    const int ahead = make_square(file, next);
    if (at(ahead) == 0) {
        // A push that promotes counts as a capture for the search.
        if (!captures_only || next == last_rank)
            add(ahead);
        const int two = make_square(file, rank + 2 * sign);
        if (!captures_only && rank == start_rank && at(two) == 0)
            out.add(from, two);
    }
    for (const int df : {-1, 1}) {
        if (!on_board(file + df, next))
            continue;
        const int to = make_square(file + df, next);
        const Cell target = at(to);
        if (target != 0 && (target > 0) != (sign > 0))
            add(to);
        else if (target == 0 && to == en_passant_)
            out.add(from, to);
    }
}

void Position::pseudo_moves(MoveList &out, bool captures_only) const noexcept
{
    const int sign = sign_of(side_);
    for (int from = 0; from < kSquares; ++from) {
        const Cell cell = board_[static_cast<std::size_t>(from)];
        if (cell == 0 || (cell > 0) != (sign > 0))
            continue;
        const int piece = piece_of(cell);
        const int file = file_of(from);
        const int rank = rank_of(from);

        const auto add_target = [&](int f, int r) {
            const int to = make_square(f, r);
            const Cell target = at(to);
            if (target == 0) {
                if (!captures_only)
                    out.add(from, to);
                return true;
            }
            if ((target > 0) != (sign > 0))
                out.add(from, to);
            return false;   // blocked
        };

        switch (piece) {
        case kPawn:
            add_pawn_moves(out, from, captures_only);
            break;
        case kKnight:
            for (const auto &step : kKnightSteps) {
                if (on_board(file + step[0], rank + step[1]))
                    (void)add_target(file + step[0], rank + step[1]);
            }
            break;
        case kBishop:
        case kRook:
        case kQueen:
            for (const auto *directions : {&kDiagonals, &kStraights}) {
                if ((directions == &kDiagonals && piece == kRook) || (directions == &kStraights && piece == kBishop))
                    continue;
                for (const auto &d : *directions) {
                    int f = file + d[0];
                    int r = rank + d[1];
                    while (on_board(f, r) && add_target(f, r)) {
                        f += d[0];
                        r += d[1];
                    }
                }
            }
            break;
        case kKing: {
            for (const auto &step : kKingSteps) {
                if (on_board(file + step[0], rank + step[1]))
                    (void)add_target(file + step[0], rank + step[1]);
            }
            if (captures_only)
                break;
            const int base = side_ == Colour::white ? 0 : 56;
            if (from != base + 4)
                break;
            const Colour enemy = opposite(side_);
            const int king_right = side_ == Colour::white ? kWhiteKingside : kBlackKingside;
            const int queen_right = side_ == Colour::white ? kWhiteQueenside : kBlackQueenside;
            const bool safe_start = !attacked(from, enemy);
            if (safe_start && (castling_ & king_right) != 0 && at(base + 5) == 0 && at(base + 6) == 0
                && at(base + 7) == sign * kRook && !attacked(base + 5, enemy) && !attacked(base + 6, enemy))
                out.add(from, base + 6);
            if (safe_start && (castling_ & queen_right) != 0 && at(base + 3) == 0 && at(base + 2) == 0 && at(base + 1) == 0
                && at(base) == sign * kRook && !attacked(base + 3, enemy) && !attacked(base + 2, enemy))
                out.add(from, base + 2);
            break;
        }
        default:
            break;
        }
    }
}

Position Position::after(Move m) const noexcept
{
    Position p = *this;
    const int sign = sign_of(side_);
    const Cell cell = board_[m.from];
    const int piece = piece_of(cell);
    bool capture = board_[m.to] != 0;

    if (piece == kPawn && m.to == en_passant_ && !capture) {
        p.board_[static_cast<std::size_t>(make_square(file_of(m.to), rank_of(m.from)))] = 0;
        capture = true;
    }
    p.halfmove_ = (piece == kPawn || capture) ? 0 : halfmove_ + 1;
    p.board_[m.to] = m.promotion != 0 ? static_cast<Cell>(sign * m.promotion) : cell;
    p.board_[m.from] = 0;

    if (piece == kKing) {
        p.king_[static_cast<std::size_t>(side_index(side_))] = m.to;
        if (std::abs(m.to - m.from) == 2) {
            const bool kingside = m.to > m.from;
            const int rook_from = kingside ? m.from + 3 : m.from - 4;
            const int rook_to = kingside ? m.from + 1 : m.from - 1;
            p.board_[static_cast<std::size_t>(rook_to)] = p.board_[static_cast<std::size_t>(rook_from)];
            p.board_[static_cast<std::size_t>(rook_from)] = 0;
        }
    }

    // Moving a king or a rook, or capturing a rook, ends the castling it allows.
    for (const int square : {static_cast<int>(m.from), static_cast<int>(m.to)}) {
        switch (square) {
        case 4: p.castling_ &= ~(kWhiteKingside | kWhiteQueenside); break;
        case 60: p.castling_ &= ~(kBlackKingside | kBlackQueenside); break;
        case 0: p.castling_ &= ~kWhiteQueenside; break;
        case 7: p.castling_ &= ~kWhiteKingside; break;
        case 56: p.castling_ &= ~kBlackQueenside; break;
        case 63: p.castling_ &= ~kBlackKingside; break;
        default: break;
        }
    }

    p.en_passant_ = (piece == kPawn && std::abs(m.to - m.from) == 16) ? (m.from + m.to) / 2 : -1;
    p.side_ = opposite(side_);
    if (side_ == Colour::black)
        ++p.fullmove_;
    return p;
}

bool Position::leaves_king_safe(Move m) const noexcept
{
    const Colour mover = side_;
    const Position p = after(m);
    return !p.attacked(p.king_square(mover), opposite(mover));
}

MoveList Position::legal_moves() const noexcept
{
    MoveList pseudo;
    pseudo_moves(pseudo, false);
    MoveList legal;
    for (const Move &m : pseudo) {
        if (leaves_king_safe(m))
            legal.moves[static_cast<std::size_t>(legal.count++)] = m;
    }
    return legal;
}

bool Position::is_legal(Move m) const noexcept
{
    const MoveList legal = legal_moves();
    return std::find(legal.begin(), legal.end(), m) != legal.end();
}

Status Position::status() const noexcept
{
    const MoveList legal = legal_moves();
    if (legal.count == 0)
        return in_check() ? Status::checkmate : Status::stalemate;
    if (halfmove_ >= 100)
        return Status::fifty_moves;

    int others = 0;
    int minor = 0;
    int bishops[2] = {0, 0};   // on dark and on light squares
    for (int sq = 0; sq < kSquares; ++sq) {
        const int piece = piece_of(board_[static_cast<std::size_t>(sq)]);
        if (piece == 0 || piece == kKing)
            continue;
        if (piece == kKnight || piece == kBishop) {
            ++minor;
            if (piece == kBishop)
                ++bishops[(file_of(sq) + rank_of(sq)) & 1];
        } else {
            ++others;
        }
    }
    if (others == 0 && (minor == 0 || minor == 1 || (bishops[0] + bishops[1] == minor && (bishops[0] == 0 || bishops[1] == 0))))
        return Status::insufficient_material;
    return Status::playing;
}

std::uint64_t Position::perft(int depth) const noexcept
{
    if (depth <= 0)
        return 1;
    const MoveList legal = legal_moves();
    if (depth == 1)
        return static_cast<std::uint64_t>(legal.count);
    std::uint64_t total = 0;
    for (const Move &m : legal)
        total += after(m).perft(depth - 1);
    return total;
}

bool parse_move(const Position &pos, const std::string &text, Move &out)
{
    if (text.size() != 4 && text.size() != 5)
        return false;
    int from = 0;
    int to = 0;
    if (!parse_square(text[0], text[1], from) || !parse_square(text[2], text[3], to))
        return false;
    int promotion = 0;
    if (text.size() == 5) {
        promotion = piece_from_letter(text[4]);
        if (promotion < kKnight || promotion > kQueen)
            return false;
    }
    const MoveList legal = pos.legal_moves();
    for (const Move &m : legal) {
        if (m.from != from || m.to != to)
            continue;
        // A promotion without a letter is a queen.
        if (m.promotion == promotion || (promotion == 0 && m.promotion == kQueen)) {
            out = m;
            return true;
        }
    }
    return false;
}

std::string move_text(Move m)
{
    std::string s = square_name(m.from) + square_name(m.to);
    if (m.promotion != 0)
        s += piece_letter(m.promotion);
    return s;
}

std::string to_san(const Position &pos, Move m)
{
    const int piece = piece_of(pos.at(m.from));
    std::string s;
    if (piece == kKing && std::abs(m.to - m.from) == 2) {
        s = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        const bool capture = pos.at(m.to) != 0 || (piece == kPawn && file_of(m.from) != file_of(m.to));
        if (piece == kPawn) {
            if (capture) {
                s += file_letter(m.from);
                s += 'x';
            }
        } else {
            s += static_cast<char>(std::toupper(static_cast<unsigned char>(piece_letter(piece))));
            bool same_file = false;
            bool same_rank = false;
            bool ambiguous = false;
            const MoveList legal = pos.legal_moves();
            for (const Move &o : legal) {
                if (o.to != m.to || o.from == m.from || piece_of(pos.at(o.from)) != piece)
                    continue;
                ambiguous = true;
                same_file = same_file || file_of(o.from) == file_of(m.from);
                same_rank = same_rank || rank_of(o.from) == rank_of(m.from);
            }
            if (ambiguous) {
                if (!same_file)
                    s += file_letter(m.from);
                else if (!same_rank)
                    s += rank_digit(m.from);
                else
                    s += square_name(m.from);
            }
            if (capture)
                s += 'x';
        }
        s += square_name(m.to);
        if (m.promotion != 0) {
            s += '=';
            s += static_cast<char>(std::toupper(static_cast<unsigned char>(piece_letter(m.promotion))));
        }
    }
    const Position next = pos.after(m);
    if (next.in_check())
        s += next.legal_moves().count == 0 ? '#' : '+';
    return s;
}

Game::Game()
{
    new_game();
}

void Game::new_game()
{
    positions_.assign(1, Position::start());
    moves_.clear();
    san_.clear();
}

bool Game::load(const std::string &fen)
{
    Position p;
    if (!Position::from_fen(fen, p))
        return false;
    positions_.assign(1, p);
    moves_.clear();
    san_.clear();
    return true;
}

bool Game::play(Move m)
{
    if (result() != Result::playing || !position().is_legal(m))
        return false;
    san_.push_back(to_san(position(), m));
    positions_.push_back(position().after(m));
    moves_.push_back(m);
    return true;
}

bool Game::undo()
{
    if (moves_.empty())
        return false;
    positions_.pop_back();
    moves_.pop_back();
    san_.pop_back();
    return true;
}

Result Game::result() const noexcept
{
    switch (position().status()) {
    case Status::checkmate:
        return position().side() == Colour::white ? Result::black_wins : Result::white_wins;
    case Status::stalemate:
        return Result::stalemate;
    case Status::fifty_moves:
        return Result::fifty_moves;
    case Status::insufficient_material:
        return Result::insufficient_material;
    case Status::playing:
        break;
    }
    const std::string current = position().key();
    int seen = 0;
    for (const Position &p : positions_) {
        if (p.key() == current)
            ++seen;
    }
    return seen >= 3 ? Result::repetition : Result::playing;
}

} // namespace chess
