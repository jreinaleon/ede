# ede-sheet

The spreadsheet of EDE (catalogue no. 51), the "Calc" of the office tools. New (2026-12-23).
Spartan on purpose: tables and formulas in plain CSV files, nothing else.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- ede-office-core (`ede::edesheet`: CSV and formulas)
- ede-editor-core (`FileText.h` only: encodings, line endings, safe writing)

## Build

`tools/build.sh ede-sheet` from the root of `ede`; tests with `--tests`.
`-DEDE_SHEET_SANITIZE=ON` builds with ASan and UBSan.

## Specification

- `ede-sheet [FILE]`; a file that does not exist is made when the sheet is saved. The menu entry
  is "Spreadsheet", in Office.
- The file is CSV (comma, decimal point): the formulas are saved as typed, starting with `=`.
  UTF-8 or Windows-1252 and the line endings are kept; a sheet that no longer fits Windows-1252
  is saved as UTF-8. Every row is written with the same number of fields.
- Formulas are those of `edesheet` (`base/ede-office-core/CLAUDE.md`), with `$` to keep a column
  or row. Numbers are kept and shown with a decimal point in every language. Where the locale's
  decimal mark is a comma, `1,5` typed in a cell becomes `1.5` (not inside formulas, nor in
  files or pasted text).
- Above the grid: the selected cell (type another and Enter to go there) and what the cell holds.
  The status line shows sum, average and count of the selection, or what is wrong with a formula.
- Keys: type to replace a cell, F2 or double click to change it, Escape to leave it as it was,
  Enter/Tab (with Shift) to accept and move, arrows, Ctrl+arrows, Home, End, Page Up/Down,
  Shift to select, Delete to empty. The headers select rows and columns.
- Edit menu (also on the right button): undo, redo, cut, copy, paste, clear, select all, fill
  down (Ctrl+D) and right (Ctrl+R), insert and delete rows and columns (references follow).
- Copy gives other programs the values, separated by tabs; pasted back here it keeps the
  formulas and moves their references. Cut empties the cells at once and pastes unchanged.
- `core/model.{h,cpp}`: cells, values, file, undo; no window, tested by `tests/test_model.cpp`.
  `grid.{h,cpp}`: the grid. `ede-sheet.cpp`: the window.
- Safeguards: 100000 rows, columns to ZZ, 500000 cells in the used rectangle, files of 8 MiB,
  200 steps of undo.

## Pending

- No formats, styles, merged cells, charts, several sheets, printing, sorting or searching.
  Column widths are fitted on opening and are not saved.
- Only `SUM`/`SUMA` and `AVG`/`MEDIA`.
- A CSV separated by `;` opens as one column.
- References in other cells don't follow cells moved with cut and paste.
- The cells have no names for screen readers.
- The whole sheet is worked out again after each change: big sheets may be slow.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.47 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
