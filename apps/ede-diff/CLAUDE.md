# ede-diff

The file comparison of EDE: two text files side by side with their differences (catalogue
no. 39). New (2026-12-23). It is a front end of `diff` and only writes the patch that is asked
for.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `diff` (diffutils); without it the window says so.

## Build

`tools/build.sh ede-diff` from the root of `ede`; tests with `--tests`.

## Specification

- `ede-diff [FILE [FILE]]`; also "Open..." above each side (Ctrl+O, Ctrl+Shift+O) and files
  dropped on the window: one goes to the side it falls on, two are both.
- `core/diff.{h,cpp}`: reading the files, the commands, the hunks of `diff -a -U0` turned into
  rows side by side, and the text made safe to draw. No window; tested with the real `diff` by
  `tests/test_diff.cpp`. `diff` runs through `edelib/Child.h` with no shell, without blocking.
- `view.{h,cpp}`: the two panes (line numbers; changed lines amber with the changed part
  stronger, removed red, added green), the strip with where the differences are, scrolling and
  the selection of lines of one side (Ctrl+C; selecting also fills FLTK's selection buffer).
- F7/F8 or Alt+Up/Down: previous and next difference. F5 reads the files again; they are not
  watched. "Swap", "Ignore spaces" (`diff -w`) and "Ignore case" (`diff -i`). There is no
  "ignore blank lines": with it the lines outside the hunks no longer correspond.
- "Save patch..." (Ctrl+S) writes `diff -u` of the two files, with nothing ignored.
- Safeguards: only regular files, up to 16 MiB each; a line is drawn up to 2000 characters;
  bytes that are not UTF-8 are drawn as Latin-1. A file with a NUL byte is only said to be
  equal or different. Different line endings or a missing final line break are said in the
  status line, since the colours alone don't show why those lines differ.

## Pending

- No folders, no editing or merging, no third file, one pair per window.
- What is drawn in the panes has no names for screen readers.
- Very wide characters may leave the horizontal scroll a little short.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.42 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
