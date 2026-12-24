# ede-terminal

EDE's terminal. New (2026-12-24).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-term-core (find_package(ede-term-core))

## Build

`tools/build.sh ede-terminal` from the root of `ede`.

## Specification

- A window with a menu, a row of tabs and one `edeterm::Terminal` for each. What the terminal
  does (wrapping, keys, copy and paste, schemes) is in `ede-term-core/CLAUDE.md`.
- Tabs: drag to reorder (or Ctrl+Shift+PageUp/Down), middle click or the cross to close, "+" or
  Ctrl+Shift+T for a new one in the same directory, Ctrl+Tab and Ctrl+PageUp/Down to change.
  Closing with a program running asks first.
- Preferences: font (fixed width ones), size, colours and lines kept, applied at once.
- `ede-terminal [-w DIR] [-T TITLE] [--hold] [-e command args...]`. A tab closes when its
  program ends, unless `--hold` or the program could not be run.
- It is the default of `preferred.terminal`, which `ede-launch` uses.

## Pending

- Each launch is a process of its own; other windows learn new preferences on their next start.
- No manual in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- ⬜ Test 6.55 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
