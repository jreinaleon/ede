# ede-screenshot

The screenshot tool of EDE: the whole screen, one window or a region, after a delay, saved or
copied to the clipboard (catalogue no. 9). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `grim` (takes the picture), `slurp` (chooses a window or a region), `wl-copy`
  of `wl-clipboard` (clipboard). Without one of them what needs it is off and says why.

## Build

`tools/build.sh ede-screenshot` from the root of `ede`; tests with `--tests`.

## Specification

- A front end: the picture is taken by `grim` into a temporary PNG in `$XDG_RUNTIME_DIR`, shown
  in the window, then saved (default: the user's pictures folder, `Screenshot_DATE_TIME.png`) or
  copied with `wl-copy`. Programs are run without a shell and never block the window
  (`edelib/Child.h` of ede-core; the rest is in `core/capture.{h,cpp}`, both tested by
  `tests/test_capture.cpp`).
- The window hides while the picture is taken. Order: choose (window or region), wait the delay,
  take, so the delay can be used to open a menu inside the chosen area.
- A window is chosen with `slurp -r` among the rectangles that `ede-compositor` answers to its
  IPC command `windows`; on another compositor that choice is off. The picture is what the
  screen shows in that rectangle, so a window on top of the chosen one is in it.
- `--screen`, `--window`, `--region` take the picture at once (for key bindings); `--delay N`.
- Key bindings (ede-core `data/defaults.sql`): Print the screen, Shift+Print a region,
  Ctrl+Print a window.
- The compositor has to offer `wlr-screencopy`; if it does not, the window says what grim says.

## Pending

- No screen recording (catalogue no. 33). One screen cannot be chosen by name: "whole screen"
  is all of them together.
- The copied picture is PNG only.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ On the real screen: the three choices, the delay with a menu open, the Print keys, copy
  and paste into another program, save.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
