# ede-files

File manager of EDE Desktop 3.0 (catalogue no. 2, `ede/docs/02-application-catalog.md`). **Not ported yet**: the code is the original EDE 1.x/2.x `efiler` (this repository was called `efiler` until 2026-12-18; the program name is decided when it is ported) (Vedran Ljubovic, 2006–2008; last commit in 2016), which does not build on EDE 3.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## State

- No `CMakeLists.txt` yet (the original build is `Makefile` and `Jamfile`, both obsolete). **The CI of this repository fails until the port is done**; Jose knows and accepts it (2026-12-17). The repository is not in the active list of `tools/repos.txt` for the same reason.
- About 250 KB of C++: `EDE_FileIconView`, `EDE_FileDetailsView`, `EDE_DirTree`, `EDE_Browser`, `OpenWith`, `Properties`, `fileops`, `filesystem`, `mailcap`, with the FLU wrap group and `Fl_Icon_Browser`. The original copyrights are kept.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core 3.3))
- ede-data
- ede-fltk

## Pending (to port)

- Add a `CMakeLists.txt` that uses the rules of ede-core (`ede_program()`), and add the repository to `tools/repos.txt` of `jreinaleon/ede`.
- Remove the X11 parts (`X11/xpm.h`, `FL/x.H` for the window icon) and adapt what uses parts of edelib that were removed (Config, etc.).
- Wayland only: no XWayland, no X11 drag and drop.
- Replace the old file functions with `std::filesystem` where it is simple.
- The ideas of the original `TODO` file (drag and drop in the tree, notifications from edelib, the freedesktop Trash protocol).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
