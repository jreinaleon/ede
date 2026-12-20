// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tests of the eChess rules and of the computer player. No FLTK, no display.
//
// The perft numbers (how many positions a depth of moves reaches) are the standard ones
// for the start position and for five positions made to catch the usual mistakes of a
// move generator: castling, en passant, promotions and pins.

#include "book.h"
#include "chess.h"
#include "engine.h"

#include <cstdio>
#include <random>
#include <sstream>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char *what, int line)
{
    if (!ok) {
        std::printf("FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define CHECK(x) check((x), #x, __LINE__)

chess::Position position(const char *fen)
{
    chess::Position p;
    if (!chess::Position::from_fen(fen, p)) {
        std::printf("FAIL: bad FEN in the test: %s\n", fen);
        ++failures;
        return chess::Position::start();
    }
    return p;
}

struct Perft {
    const char *name;
    const char *fen;
    int depth;
    std::uint64_t counts[5];
};

void test_perft()
{
    const Perft cases[] = {
        {"start", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4, {20, 400, 8902, 197281, 0}},
        {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, {48, 2039, 97862, 0, 0}},
        {"endgame with pins", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 4, {14, 191, 2812, 43238, 0}},
        {"castling and promotion", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3, {6, 264, 9467, 0, 0}},
        {"promotion with capture", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, {44, 1486, 62379, 0, 0}},
        {"middlegame", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, {46, 2079, 89890, 0, 0}},
    };
    for (const Perft &c : cases) {
        const chess::Position p = position(c.fen);
        for (int d = 1; d <= c.depth; ++d) {
            const std::uint64_t got = p.perft(d);
            if (got != c.counts[d - 1]) {
                std::printf("FAIL perft %s depth %d: got %llu, expected %llu\n", c.name, d,
                            static_cast<unsigned long long>(got), static_cast<unsigned long long>(c.counts[d - 1]));
                ++failures;
            }
        }
    }
}

void test_fen()
{
    const std::string start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    CHECK(chess::Position::start().fen() == start);
    const char *const odd = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R b Kq - 12 30";
    CHECK(position(odd).fen() == odd);
    CHECK(position("rnbqkbnr/ppp1pppp/8/8/3pP3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 3").en_passant() == 20);

    chess::Position p;
    CHECK(!chess::Position::from_fen("", p));
    CHECK(!chess::Position::from_fen("nonsense", p));
    CHECK(!chess::Position::from_fen("8/8/8/8/8/8/8/8 w - - 0 1", p));                       // no kings
    CHECK(!chess::Position::from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBN w KQkq - 0 1", p));   // short rank
    CHECK(!chess::Position::from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1", p));
    CHECK(!chess::Position::from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQxq - 0 1", p));
    CHECK(!chess::Position::from_fen("P3k3/8/8/8/8/8/8/4K3 w - - 0 1", p));                   // pawn on the last rank
    CHECK(!chess::Position::from_fen("4k3/8/8/8/8/8/4R3/4K3 w - - 0 1", p));                  // black king attacked, white to move
    CHECK(!chess::Position::from_fen("4k3/8/8/8/8/8/8/4K3 w - e3 0 1", p));                   // en passant on the wrong rank
    // A castling right without its rook is dropped.
    CHECK(position("4k3/8/8/8/8/8/8/4K3 w KQkq - 0 1").castling() == 0);
}

void test_status()
{
    // Fool's mate.
    chess::Game g;
    for (const char *m : {"f2f3", "e7e5", "g2g4", "d8h4"}) {
        chess::Move mv;
        CHECK(chess::parse_move(g.position(), m, mv));
        CHECK(g.play(mv));
    }
    CHECK(g.position().status() == chess::Status::checkmate);
    CHECK(g.result() == chess::Result::black_wins);
    CHECK(g.san_at(3) == "Qh4#");
    chess::Move later;
    CHECK(!chess::parse_move(g.position(), "a2a3", later));
    CHECK(!g.play(chess::Move{8, 16, 0}));   // the game is over

    CHECK(position("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1").status() == chess::Status::stalemate);
    CHECK(position("8/8/8/4k3/8/8/3K4/8 w - - 0 1").status() == chess::Status::insufficient_material);
    CHECK(position("8/8/8/4k3/8/8/3KB3/8 w - - 0 1").status() == chess::Status::insufficient_material);
    CHECK(position("8/8/8/4k3/8/8/3KN3/8 w - - 0 1").status() == chess::Status::insufficient_material);
    CHECK(position("8/8/8/4k3/8/8/3K3R/8 w - - 0 1").status() == chess::Status::playing);
    CHECK(position("8/8/8/4k3/8/8/3KP3/8 w - - 0 1").status() == chess::Status::playing);
    CHECK(position("8/8/4kb2/8/8/8/3B4/4K3 w - - 0 1").status() == chess::Status::insufficient_material);   // bishops on the same colour
    CHECK(position("8/8/4kb2/8/8/8/4B3/4K3 w - - 0 1").status() == chess::Status::playing);                // on different colours
    CHECK(position("4k3/8/8/8/8/8/8/R3K3 w - - 100 80").status() == chess::Status::fifty_moves);
    CHECK(position("4k3/8/8/8/8/8/8/R3K3 w - - 99 80").status() == chess::Status::playing);
}

void test_repetition()
{
    chess::Game g;
    const char *const shuffle[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    for (int round = 0; round < 2; ++round) {
        for (const char *m : shuffle) {
            chess::Move mv;
            CHECK(chess::parse_move(g.position(), m, mv));
            CHECK(g.result() == chess::Result::playing);
            CHECK(g.play(mv));
        }
    }
    CHECK(g.result() == chess::Result::repetition);
    CHECK(g.undo());
    CHECK(g.result() == chess::Result::playing);
}

void test_rules_details()
{
    // Castling is refused through an attacked square, and when the king is in check.
    CHECK(!position("4k3/8/8/8/8/5r2/8/4K2R w K - 0 1").is_legal({4, 6, 0}));
    CHECK(position("4k3/8/8/8/8/8/8/4K2R w K - 0 1").is_legal({4, 6, 0}));
    CHECK(!position("4k3/8/8/8/8/4r3/8/4K2R w K - 0 1").is_legal({4, 6, 0}));
    // The rook may be attacked, only the squares of the king matter.
    CHECK(position("r3k3/8/8/8/8/8/8/R3K3 w Qq - 0 1").is_legal({4, 2, 0}));
    CHECK(position("1r2k3/8/8/8/8/8/8/R3K3 w Q - 0 1").is_legal({4, 2, 0}));
    // A pinned piece cannot leave the line.
    CHECK(!position("4k3/8/8/8/4r3/8/4N3/4K3 w - - 0 1").is_legal({12, 29, 0}));
    // En passant, and the pawn that is taken disappears.
    chess::Position ep = position("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    CHECK(ep.is_legal({36, 43, 0}));
    CHECK(ep.after({36, 43, 0}).at(35) == 0);
    // Promotion gives four moves.
    int promotions = 0;
    for (const chess::Move &m : position("8/P6k/8/8/8/8/8/4K3 w - - 0 1").legal_moves())
        promotions += m.promotion != 0 ? 1 : 0;
    CHECK(promotions == 4);
}

void test_san()
{
    chess::Game g;
    const char *const moves[] = {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6", "b5a4", "g8f6", "e1g1"};
    const char *const san[] = {"e4", "e5", "Nf3", "Nc6", "Bb5", "a6", "Ba4", "Nf6", "O-O"};
    for (std::size_t i = 0; i < 9; ++i) {
        chess::Move mv;
        CHECK(chess::parse_move(g.position(), moves[i], mv));
        CHECK(g.play(mv));
        CHECK(g.san_at(i) == san[i]);
    }
    CHECK(g.plies() == 9);

    // Two rooks that reach the same square.
    chess::Position two = position("7k/8/8/8/8/8/8/R3R1K1 w - - 0 1");
    chess::Move a, b;
    CHECK(chess::parse_move(two, "a1c1", a));
    CHECK(chess::parse_move(two, "e1c1", b));
    CHECK(chess::to_san(two, a) == "Rac1");
    CHECK(chess::to_san(two, b) == "Rec1");
    // Capture, promotion with check, queenside castling.
    chess::Position pr = position("6k1/4P3/8/8/8/8/8/4K3 w - - 0 1");
    chess::Move m;
    CHECK(chess::parse_move(pr, "e7e8q", m));
    CHECK(chess::to_san(pr, m) == "e8=Q+");
    chess::Position cap = position("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1");
    CHECK(chess::parse_move(cap, "e4d5", m));
    CHECK(chess::to_san(cap, m) == "exd5");
    chess::Position queenside = position("4k3/8/8/8/8/8/8/R3K3 w Q - 0 1");
    CHECK(chess::parse_move(queenside, "e1c1", m));
    CHECK(chess::to_san(queenside, m) == "O-O-O");
    // A promotion without a letter is a queen; bad text is refused.
    CHECK(chess::parse_move(pr, "e7e8", m) && m.promotion == chess::kQueen);
    CHECK(!chess::parse_move(pr, "e7e8k", m));
    CHECK(!chess::parse_move(pr, "e7", m));
    CHECK(!chess::parse_move(pr, "z9a1", m));
    CHECK(chess::move_text(m).empty() == false);
}

void test_engine()
{
    // Mate in one: the back rank.
    const chess::Position mate = position("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1");
    const chess::Choice c = chess::choose(mate, 2, 1000000);
    CHECK(c.valid);
    CHECK(chess::move_text(c.move) == "a1a8");
    CHECK(c.score >= chess::kMateScore - 10);

    // A queen left without defence is taken.
    const chess::Choice t = chess::choose(position("4k3/8/8/3q4/8/8/8/3QK3 w - - 0 1"), 2, 1000000);
    CHECK(chess::move_text(t.move) == "d1d5");

    // A defended piece is not taken with the queen.
    const chess::Choice defended = chess::choose(position("4k3/8/2p5/3p4/8/8/8/3QK3 w - - 0 1"), 3, 1000000);
    CHECK(chess::move_text(defended.move) != "d1d5");

    // No move: the answer says so.
    const chess::Choice none = chess::choose(position("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"), 3, 1000000);
    CHECK(!none.valid);

    // A tiny limit still gives a legal move.
    const chess::Position start = chess::Position::start();
    const chess::Choice tiny = chess::choose(start, 6, 50);
    CHECK(tiny.valid && start.is_legal(tiny.move));

    // Random choice among equal moves always gives a legal one.
    std::mt19937 rng(3);
    for (int i = 0; i < 10; ++i) {
        const chess::Choice r = chess::choose(start, 1, 100000, &rng, 60);
        CHECK(r.valid && start.is_legal(r.move));
    }
    // ... but never gives away a mate in one.
    const chess::Choice sure = chess::choose(mate, 2, 1000000, &rng, 60);
    CHECK(chess::move_text(sure.move) == "a1a8");

    // A whole game of the engine against itself stays legal, however it ends.
    chess::Game g;
    std::mt19937 r2(11);
    for (int ply = 0; ply < 160 && g.result() == chess::Result::playing; ++ply) {
        const chess::Choice pick = chess::choose(g.position(), 2, 200000, &r2, ply % 2 == 0 ? 40 : 0);
        CHECK(pick.valid);
        if (!pick.valid || !g.play(pick.move)) {
            CHECK(false);
            break;
        }
    }
    CHECK(g.plies() > 20);
}

} // namespace

// Every line of the book must be legal from the start; the book follows it and leaves it.
void test_book()
{
    const auto lines = chess::book_lines();
    CHECK(lines.size() > 40);
    std::size_t bytes = 0;
    for (const char *line : lines) {
        bytes += std::string(line).size() + 1;
        chess::Position pos = chess::Position::start();
        std::istringstream in(line);
        int n = 0;
        bool legal = true;
        for (std::string word; in >> word && legal; ++n) {
            chess::Move m;
            legal = chess::parse_move(pos, word, m) && pos.is_legal(m);
            if (legal)
                pos = pos.after(m);
            else
                std::printf("illegal book move %s (#%d) in: %s\n", word.c_str(), n + 1, line);
        }
        CHECK(legal);
    }
    CHECK(bytes < 6000);

    std::mt19937 rng(1);
    chess::Game game;
    chess::Move m;
    CHECK(chess::book_move(game, rng, m));
    CHECK(game.play(m));
    // A game that has left the book gets no move; so does a game from another position.
    chess::Game odd;
    CHECK(odd.load("8/8/8/8/8/8/k7/4K2R w K - 0 1"));
    CHECK(!chess::book_move(odd, rng, m));
    chess::Game off;
    for (const char *mv : {"a2a3", "a7a6", "h2h3", "h7h6"}) {
        chess::Move x;
        CHECK(chess::parse_move(off.position(), mv, x) && off.play(x));
    }
    CHECK(!chess::book_move(off, rng, m));
    // Playing the book against itself stays legal until it ends.
    for (int g = 0; g < 50; ++g) {
        chess::Game self;
        while (chess::book_move(self, rng, m))
            CHECK(self.play(m));
        CHECK(self.plies() >= 6);
    }
}

int main()
{
    test_perft();
    test_fen();
    test_status();
    test_repetition();
    test_rules_details();
    test_san();
    test_engine();
    test_book();
    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::puts("echess: all tests passed");
    return 0;
}
