# ede-fltk

The script that builds the FLTK of EDE: branch `claude/accesskit-prototype` of the fork
https://github.com/jreinaleon/fltk (FLTK `master`, 1.5, with EDE's Wayland changes and the
AccessKit prototype), Wayland only. Decided by Jose on 2026-12-22: the whole desktop is built
with that branch until all the branches of the fork are merged.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`.

## Build

```sh
./build-fltk.sh BUILD_DIR PREFIX && cmake --install BUILD_DIR/fltk
```

It needs `cargo` (Debian package `cargo`), which downloads the AccessKit crates.
`FLTK_REPO` and `FLTK_BRANCH` point it somewhere else.

## Keeping the branch in step (rule)

At the start of a session that builds EDE or touches FLTK, in a clone of the fork:

1. Bring `master` to upstream `master` (fast-forward only; `master` stays a clean copy) and push it.
2. Merge `master` into `claude/accesskit-prototype` (no rebase, no forced push).
3. Build the whole desktop with `tools/build-all.sh`, then push the branch.

A change EDE needs in FLTK is a commit on that branch (and on the branch proposed upstream for
it, when there is one). Do not add new files to `patches/`.

## What the branch carries

- Layer-shell windows and their menus, button coordinates (branch `wayland-layer-shell`), tooltips
  without pointer input (`wayland-tooltip-input`), seat without `wl_seat` (`wayland-seat-init`).
- Screens that are removed and Up in a menu with nothing selected (ports of patches 0006 and 0007).
- Modal windows with xdg-dialog and cursor-shape are in FLTK `master` itself (patches 0008, 0009).
- AccessKit (`FLTK_OPTION_ACCESSKIT=ON`): see `accessibility/README.md` in the fork.
- Not in it: `claude/layer-shell-single-file` (the same layer-shell code moved to its own file).

`patches/` is no longer applied: it is the record of the changes against FLTK 1.4.3, which the
table and the draft of `README.md` and `upstream/` refer to.

## Pending

- AccessKit is a prototype: not tried with Orca on the real screen, and it walks the widgets each
  time FLTK goes idle (watch the CPU use of the panel, the games and the players).
- Nothing built with this branch has been seen on the real screen. The test cases of the patches
  (`docs/04-fltk-patch-verification.md`) have not been repeated with it.
- Propose the tooltip and seat fixes upstream; layer-shell waits for review (no PR until they ask);
  the screen-removal request is drafted in `upstream/`.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
