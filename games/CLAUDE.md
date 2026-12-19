# ede-games

Small games for EDE. `main` holds the original **ede-games 1.0** sources (eFLTK, autotools, GPL-2+), unmodified except that the CVS metadata directories were left out. Authors and origins of each game: `AUTHORS`.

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
| `ecasino` | card game | 1271 | medium, no X11 |
| `emastermind` | Mastermind | 1884 | medium, some X11 to remove (done) |
| `exbill` | XBill | 1877 | high: its X11 drawing layer (`x11.cpp`, `x11-fltk.cpp`) had to be rewritten (done) |

## Discarded

- `emame`: **discarded** (decision of 2026-12-17). It is a front end for `xmame`, which is obsolete. It stays in the original import and is not ported.

## Done

The port solved the eFLTK to FLTK 1.4 conversion and the CMake layout once (`eck`), and the other games reuse them. The games do not block the compositor work (phase 8.1).
