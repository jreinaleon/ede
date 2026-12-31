# ede-fltk

FLTK 1.4.3, Wayland only, with the EDE patches (layer-shell, closing of layer menus, tooltips without input, seat without wl_seat, click coordinates, screens that are removed, screen readers) and the script that builds it.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Build

```sh
./build-fltk.sh BUILD_DIR PREFIX && cmake --install BUILD_DIR/fltk
```

## Specification

- build-fltk.sh BUILD_DIR PREFIX: clones release-$FLTK_TAG, applies patches/*.patch with git am and builds (Wayland, no X11 or OpenGL, shared libraries).
- The patches are 0001 to 0014 (layer-shell windows; closing the menus of layer surfaces; tooltips without pointer input; seat without wl_seat; button coordinates; windows kept when a screen is removed; Up in a menu with nothing selected; modal windows declared with xdg-dialog; standard cursors drawn by the compositor with cursor-shape; screen reader support through AccessKit, `FLTK_OPTION_ACCESSKIT`, turned on by the script; latched modifiers and the Super key in `Fl::event_state()`; no arrow on `Fl_Return_Button`; a drag-and-drop icon drawn by the program, `fl_wl_dnd_icon()`; the folder of a file chooser with an empty preset name). Their meaning and their status upstream, and the branches of the fork jreinaleon/fltk, are in README.md ("Upstream status").
- 0006 (the compositor removes an output, for example on a console switch with wlroots 0.19 or later) is needed by the own compositor: without it every FLTK program exits when its screen goes away.
- 0010 needs `cargo` to build and downloads accesskit-c 0.24.0 and its crates. It is the branch `ede-1.4.3` of the fork (release 1.4.3 + 0001 to 0011; 0012 to 0014 are on `claude/ede-1.4.3-dnd-icon`), which is where it is developed: regenerate the patch from there (`git format-patch`), with its test (`accessibility/test.py`) passing. The API for programs is `FL/fl_accessibility.H`.
- A fault in a patch is fixed here and in the fork branch with new commits, without rewriting wayland-layer-shell (sent to FLTK).

## Pending

- 0010: tests on the real screen with Orca; the widgets EDE draws itself (panel, applets, desktop icons) are only seen by their label or tooltip and need `fl_accessible_name()`; details and limits in `accessibility/README.md` of the fork.
- Propose 0003 (tooltips) and 0004 (seat without wl_seat) to FLTK; 0001/0002 wait for review (do not open a PR until they ask); 0006 is drafted in `upstream/output-removal-branch-1.4.md`, to send after the real-screen test.
- Raise FLTK_TAG to 1.4.5 and check whether it brings the protection of wl_keyboard_modifiers without a keymap (master has it).
- Possible fl_wl_layer_set_anchor() to fold the panel without depending on the output width.
- 1 px lost with a non-integer FLTK zoom (ceil); it could be cropped with wp_viewporter.

## How to test

- Program `test/wayland_layer_shell` of the `wayland-layer-shell` branch of the fork: tested in the VM on 2026-12-11; its test 8 (a background menu that opened at its old position after being closed with a click outside) led to 0005. Pending: repeat it in the VM with 0005.
- Full verification of 2026-12-10 in `docs/04-fltk-patch-verification.md` of the ede repository (scaling, ASan, layer cycles, weston, closed, menus).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
