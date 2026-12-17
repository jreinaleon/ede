# ede-games

Small games for EDE. `main` holds the original **ede-games 1.0** sources (eFLTK, autotools, GPL-2+), unmodified except that the CVS metadata directories were left out. Authors and origins of each game: `AUTHORS`.

Language: everything pushed to GitHub is in English; game translations are the exception. Work goes in `claude/<topic>` branches.

## Status

Imported on 2026-12-17. Nothing has been ported or built yet: eFLTK is abandoned, so the code does not build on a current system.

## Target

FLTK 1.4 (Wayland only, no X11), CMake, C++23, like the rest of EDE.

## Games, in proposed porting order

Line counts are `.cpp` and `.h` only. The difficulty is an estimate from the includes and a text search, not from a build.

| Directory | What it is | Lines | Estimate |
|---|---|---|---|
| `eck` | board game | 511 | low, no X11 |
| `equbix` | Qubix | 1054 | low to medium, no X11 |
| `ecasino` | card game | 1271 | medium, no X11 |
| `emastermind` | Mastermind | 1884 | medium, some X11 to remove |
| `exbill` | XBill | 1877 | high: its X11 drawing layer (`x11.cpp`, `x11-fltk.cpp`) has to be rewritten |

## Discarded

- `emame`: **discarded** (decision of 2026-12-17). It is a front end for `xmame`, which is obsolete. It stays in the original import and is not ported.

## First step

Port `eck` to solve the eFLTK to FLTK 1.4 conversion and the CMake layout once, then reuse both for the others. The games do not block the compositor work (phase 8.1).
