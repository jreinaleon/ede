# ede-find

File search of EDE: find files by name, content and date (catalogue no. 22). New
(2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `find` and `grep`; `plocate` (optional, the fast search by name); `ede-launch`
  to open folders; `xdg-open` (xdg-utils) to open files.

## Build

`tools/build.sh ede-find` from the root of `ede`; tests with `--tests` (they use `updatedb`
and `plocate` if installed, to test the index on a temporary folder).

## Specification

- `core/find.{h,cpp}` builds the commands and reads their output, with no window and no shell
  (every word of the user is one argument); tested by `tests/test_find.cpp`.
- Name: any part of it, or a pattern with `*` and `?`; `[` and `]` are literal. Containing
  text: a fixed string (`grep -F`), binary files left out. Both ignore case unless "Match
  case" is ticked.
- Type (all, files, folders), modified (any, last day, week, month, year), hidden files (off
  by default: they and what is in hidden folders are left out).
- "Use the index" (on when `plocate` and its database exist) asks plocate; the results are
  filtered here (folder, hidden, type, date, still there). The box is off while there is no
  name or there is a text, which the index cannot answer. Its tooltip says its date.
  `updatedb` does not index some places (removable media, `/tmp`): untick it for those.
- Without the index, `find` walks the folder: links are not followed, other disks mounted
  inside it are searched, and `/proc`, `/sys`, `/dev` and `/run` are skipped from `/`.
- The search does not block the window and can be stopped (Stop or Escape). 10000 results at
  most.
- List: name, folder (relative to the one searched), size, date; a click on a header sorts.
  Enter or double click opens (folders in the file manager, files with `xdg-open`; nothing is
  ever run). Right button, Menu key or Shift+F10: open, open containing folder, copy path
  (also Ctrl+C). Ctrl+L goes to the name. `ede-find [FOLDER]`.

## Pending

- No size filter, no several names at once, no saved searches, no regular expressions.
- No entry in the file manager ("search in this folder") nor a manual in EDE's help. Its own
  GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.29 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
