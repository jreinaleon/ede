# ede-notes

Notes (catalogue no. 35): short texts kept in a list, searched and saved as they are written.
New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)); `edelib/Fold.h`

## Build

`tools/build.sh ede-notes` from the root of `ede`; tests with `--tests`.

## Specification

- A note is one UTF-8 text file, `$XDG_DATA_HOME/ede/notes/<date>-<time>.txt` (mode 0600, folder
  0700), at most 1 MiB. Its first line with something is its title. Other files there (too big,
  not text, other extensions) are not listed and never touched.
- `core/notes.{h,cpp}`: read, list (last changed first), atomic write, delete, title, search.
  No window; tested by `tests/test_notes.cpp`.
- Saving: 1 s after typing stops, before changing note, on leaving the window, on closing and on
  SIGTERM/SIGINT/SIGHUP. An emptied or never written note has no file. What another program
  wrote is never overwritten or removed: our text then goes to a new note, and it says so.
  Coming back to the window reads the folder again.
- Left: search (every word, no case or accents) and the titles, "New note". Right: the text,
  wrapped. Bottom: what happened.
- Note menu: New (Ctrl+N), Delete (Ctrl+D, asks), Restore the deleted note (the last one, while
  the program runs), Import a text file (Ctrl+O), Export (Ctrl+E), Quit (Ctrl+Q). Edit menu:
  undo, redo, cut, copy, paste, select all, search (Ctrl+F). Escape only empties the search.
- One instance; `ede-notes --new` starts (or raises it) with an empty note.

## Pending

- No folders, tags, colours, pinned notes, formatting or notes stuck on the desktop. No key in
  the compositor for a new note. No window size kept between runs. No manual in EDE's help. Its
  own GitHub repository is not created.

## Tests in the VM

- ⬜ Test 6.39 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
