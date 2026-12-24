# ede-term-core

The terminal as a widget: static library `ede::term` (`find_package(ede-term-core)`, header
`Terminal.h`, class `edeterm::Terminal`). New (2026-12-24).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)); libvterm 0.3 or later

## Build

`tools/build.sh ede-term-core` from the root of `ede`; tests with `--tests`
(`-DEDE_TERM_SANITIZE=ON` for AddressSanitizer and UBSan).

## Specification

- `core/Screen`: libvterm's state layer (parser and modes) over our own lines. Screen and
  scrollback are one text: a change of width wraps everything again. No window, no process.
- With a shell (bash, zsh, fish) waiting at its prompt, the line being typed is left blank on a
  change of width, because the shell writes it again; this is what stops the repeated copies.
  A change of size reaches the program 80 ms after the window stops moving.
- `core/Pty`: the process (`TERM=xterm-256color`). `core/Scheme`: colour schemes,
  `schemes/*.scheme`, and the user's in `$XDG_DATA_HOME/ede/terminal/schemes`.
- `ui/Terminal`: drawing, keys, mouse, selection (primary selection too), scrollback, zoom.
  API: `start(argv, cwd)`, `stop()`, `running()`, `send()`, `text()`, `on_exit`, `on_title`.
- Keys: Ctrl+C copies if there is a selection, else interrupts; Ctrl+V pastes (so the shell's
  "quoted insert" is not on it); Ctrl+Shift+C/V, Ctrl/Shift+Insert, Shift+PageUp/Down, Ctrl with
  + - 0. A paste loses its control characters. With Shift the mouse is ours, not the program's.
- Settings, in `ede.db`: `terminal.font`, `terminal.font_size`, `terminal.scheme`,
  `terminal.scrollback` (rows in `ede-core/data/keys.sql`).

## Workarounds for libvterm 0.3.3 (keep them, both have tests)

- `CSI n b` (repeat) loops for ever when the last character has no width: it is filtered.
- A scroll region or a saved cursor outside a screen made shorter writes out of bounds: the
  state is born with 1000 rows (so its line information is long enough) and the region is reset
  on each change of size.

## Pending

- No search in the scrollback, no clickable links, no blinking cursor, no ligatures, no sixel.
- A program that redraws by itself on a change of size and is not a full-screen one may still
  leave a copy of its lines.
- Only tried headless in sway, not on the real screen. Its own GitHub repository is not created.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
