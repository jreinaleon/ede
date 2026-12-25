# ede-games

Small games for EDE. `main` holds the ported **ede-games** sources (FLTK 1.4, CMake, GPL-2+). The original ede-games 1.0 was eFLTK with autotools; its build files, Visual C++ projects, RPM spec and GNU boilerplate were removed on 2026-12-19. The `emame` directory is the original, not built. Authors and origins of each game: `AUTHORS`.

Language: everything pushed to GitHub is in English; game translations are the exception. Work goes in `claude/<topic>` branches.

## Status

Imported on 2026-12-17. The five games (eck, equbix, ecasino, emastermind, exbill) are ported to FLTK 1.4, C++23 and CMake (merged into `main`), with a warning-free build. `tools/check/no-x11.sh` of the `ede` repository finds no X11 code in the ported games (checked 2026-12-18). Not yet tested: full XBill gameplay, the eMaster Mind win/loss path, sanitizer runs for eck and equbix, full `cmake --install`, and translation installs.

## Version

In the common series (`project(ede-games VERSION 2.99.0)`; the original ede-games was 1.0 and the games keep their own history in `AUTHORS`). It does not use `ede-core`, so the third digit is not computed from git: it stays 0. Every game answers `--version` with `<game> x.y.z` (`common/Version.h`, `EDE_PROGRAM_VERSION` from `ede_game_executable()`; `exbill -v` too). CI (`.github/workflows/ci.yml`): builds on Debian sid with warnings as errors and runs `--version` of each game.

## Target

FLTK 1.4 (Wayland only, no X11), CMake, C++23, like the rest of EDE.

## Games, in porting order (all ported)

Line counts are `.cpp` and `.h` only. The estimate is the difficulty expected before the port, from the includes and a text search; the X11 parts it mentions are already removed.

| Directory | What it is | Lines | Estimate |
|---|---|---|---|
| `eck` | board game | 511 | low, no X11 |
| `equbix` | Qubix | 1054 | low to medium, no X11 |
| `ecasino` | card game (and, since 2026-12-19, a solitaire, see below) | 1271 | medium, no X11 |
| `emastermind` | Mastermind | 1884 | medium, some X11 to remove (done) |
| `exbill` | XBill | 1877 | high: its X11 drawing layer (`x11.cpp`, `x11-fltk.cpp`) had to be rewritten (done) |

## New games (2026-12-19, merged into `main` on 2026-12-20)

Written for EDE, not ported (own code, `SPDX-FileCopyrightText: 2026 Jose Reina Leon`). Each keeps its rules in a file with no FLTK, which a test in `tests/` checks alone (`ede_game_test()` in `cmake/EdeGamesTarget.cmake`, run by `ctest`). Every game installs a `.desktop` file (category `Game`, so it shows in the Games submenu of the start menu); the five ported games got theirs on 2026-12-20.

| Directory | What it is | State |
|---|---|---|
| `emines` | minesweeper: 3 levels, flags, chord (click on a number or middle button), keyboard play (arrows, space, `f`), first click never a mine | rules test passes with ASan/UBSan; drawn offscreen and looked at; not played on a real screen |
| `esudoku` | sudoku: generator with one solution (easy, medium and hard by the number of clues), pencil marks, hint, check, keypad buttons and keyboard play | rules test passes with ASan/UBSan; drawn offscreen and looked at; not played on a real screen |
| `ecasino` (solitaire) | Klondike added to ecasino: draw one or three, undo, click to pick up and click to put down, double click or right button to send a card to its foundation. `solitaire.cpp` has the rules; `solitaire_window.cpp` the window; `cards.h` the card images shared with the casino. At start a small window asks "Casino", "Solitaire" or "Quit" (closing it quits); the "Solitaire" and "Casino" buttons then switch between the two games (one window at a time; a new window is opened after the first closes) | rules test (including 40 random games that never lose or repeat a card) passes with ASan/UBSan; the chooser was drawn and its buttons and close tested, the switch was tested with a loop under headless Weston; drawn offscreen and looked at; not played on a real screen |
| `echess` | chess against the computer: legal moves with castling, en passant, promotion (a menu asks the piece), check, mate, stalemate, draws by repetition, fifty moves and lack of material; move list in algebraic notation; undo, hint, flip, side choice, 4 levels (depth 1, 2, 4 and 6 with a node limit of 5 million, so a move takes about 2 seconds at most; the two lowest levels pick at random among moves almost as good). Pieces are polygons, no image files or font needed. Board play with the keyboard too (arrows, space, enter). `chess.cpp` rules, `engine.cpp` alpha-beta search with quiescence, `book.cpp` opening book (53 well known lines, about 4 KB, used from level Casino up while the game follows a line; the test checks that every line is legal), `main.cpp` window | rules checked with the standard perft counts (start position and 5 test positions) and SAN, draw and engine tests, under ASan/UBSan; drawn offscreen and looked at; not played on a real screen; the engine has no transposition table |

## Build and menu (2026-12-20)

`ede-games` is in `tools/repos.txt` after `ede-core` (`ede-games: ede-fltk ede-core |` in `tools/modules.txt`; ede-core is optional for CMake and only gives the games the "rounded corners" setting, 2026-12-25), so `tools/build-all.sh`, `tools/build.sh ede-games` and `tools/make-deb.sh` build and install it. Before that the games were never built by the scripts and had no `.desktop` files, so they did not show in the start menu. Checked on ede-sid on 2026-12-20: `tools/build.sh --no-deps --tests ede-games` builds the eight games (4 tests pass), each answers `--version` and starts in the running EDE session, and the start-menu dump (`ede-menu-spec-test`) lists all eight under Games. `msgfmt` needs the `gettext` package (now in `tools/deps-build.txt`); without it the translations are skipped with a CMake warning.

## Pending

**To test by Jose on a real screen, with real mouse and keyboard:** `emines`, `esudoku`, the solitaire and the start dialog of `ecasino`, `echess` (including the promotion menu and the opening book). Every game has a Spanish `es.po` and translated `.desktop` names (2026-12-21); `common/Nls.h` gives `_`, `N_` and `ede_games_nls()`. Open ideas: the window icon of each game (the icons are only used by the menu now).

## Icons (2026-12-20)

Each game has its own icon in `icons/`: `<game>.svg` is the source (drawn for EDE, flat, readable at 16 px) and `icons/<size>/<game>.png` (16, 22, 32, 48, 64, 128) are rendered from it with a browser (Chromium through Playwright, transparent background). The top `CMakeLists.txt` installs them in `share/icons/hicolor/{scalable,NxN}/apps`, and each `.desktop` names its game (`Icon=<game>`). When an SVG changes, render the PNGs again.

## Clean-up (2026-12-19)

- Removed the autotools files of the top level and of the subdirectories (`configure.in`, `Makefile.am`, `Makefile.in`, `aclocal.m4`, `config.*`, `depcomp`, `install-sh`, `missing`, `mkinstalldirs`, `stamp-h.in`, `config.h.in`, `build.gcc`), `ede-games.spec` (it still required efltk), `vcpp/` (VC++ projects), `INSTALL`, `ChangeLog`, `NEWS`. `README` is rewritten for the CMake build.
- CI (`.github/workflows/ci.yml`): the X11 development packages are no longer listed; the games need only FLTK 1.4 and Wayland packages.
- `tools/check/no-x11.sh` finds no X11 code in `games/`. **Note:** the patched FLTK (`ede-fltk`) still links `libX11.so.6` in this build, so the games do too, through the library, not through their code. Open in FLTK's build, not here.
- Checked on 2026-12-19 with FLTK 1.4.3 + the ede-fltk patches (Wayland, no X11, built in a cloud session): all five games build with `-Werror` and with `-fsanitize=address,undefined`; each answers `--version`; each starts and stays running for 6 to 8 seconds on headless Weston with no ASan or UBSan report. Still **not tested**: gameplay (XBill, the eMastermind win and loss path), the full `cmake --install`, translation installs, and the screen.

## Discarded

- `emame`: **discarded** (decision of 2026-12-17). It is a front end for `xmame`, which is obsolete. It stays in the original import and is not ported.

## Done

The port solved the eFLTK to FLTK 1.4 conversion and the CMake layout once (`eck`), and the other games reuse them. The games do not block the compositor work (phase 8.1).

## Rounded corners (2026-12-25)

With ede-core, every game links edelib_gui and `common/Rounded.cpp` makes it follow the rounded corners settings (`theme.rounded*`), read at start.
