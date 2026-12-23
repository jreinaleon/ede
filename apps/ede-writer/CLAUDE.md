# ede-writer

Writer, the word processor of EDE: documents in Markdown, with a preview beside the text. One window, one document. New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- ede-editor-core: the window (`PadWindow`: files, editing, search) and the editor
- ede-office-core: `ede::edemark`, Markdown to HTML with CSV tables and charts
- pango and cairo (`libpango1.0-dev`), for the PDF
- at run time: `gnuplot-nox`, optional (without it a chart is shown as a table); `lp` (`cups-client`), optional, to print

## Build

`tools/build.sh ede-writer` from the root of `ede`; tests with `--tests`. `-DEDE_WRITER_SANITIZE=ON` builds with ASan and UBSan.

## Specification

- `ede-writer [FILE]`; `--help`, `--version`. A file that does not exist yet is a new document with that name. Save As adds `.md` to a name without extension.
- File, Edit, Search and View are those of `epad`. Word wrap is on.
- Toolbar (`edelib/ToolBar.h`): that of `PadWindow` (new, open, save, undo, redo, cut, copy, paste, find), then print, PDF, bold, italic, code, link, heading, lists, quote, table, bar chart and picture. Icons of the theme; where it lacks one, a short text. What the toolbar does is also in the menus.
- File also has Export as PDF, Export as HTML and Print (Ctrl+P). `core/export.{h,cpp}` draws the HTML of the preview with cairo and pango on the paper of the locale (no window, tested by `tests/test_export.cpp`); the HTML file has its pictures inside. Print asks first and sends the PDF to the default printer with `lp`.
- View: Preview (F9) shows or hides it; Refresh Preview (F5) reads the CSV files and pictures again. The bar between text and preview can be dragged.
- Insert: a table, bar chart or line chart from a CSV file, or a picture. The file must be in the folder of the document (a document without a name is saved first); it goes in as a paragraph of its own.
- Format: bold (Ctrl+B), italic (Ctrl+I), headings 1 to 3 (Ctrl+1 to Ctrl+3), bulleted and numbered lists, quote, code; each takes itself away when it is there.
- Insert also has a link (Ctrl+K). A picture wider than the preview is shown smaller.
- The preview is made 0.4 s after the last key, in a thread of its own (`preview.{h,cpp}`: a chart waits for gnuplot). Its files are in a private folder under `XDG_RUNTIME_DIR`, removed at exit. It keeps its position; while writing at the end of the text it follows the end.
- Links of the document are shown as underlined text and are not followed (`ede-office-core`).
- `core/format.{h,cpp}`: what the menus do to the text, with no window, tested by `tests/test_format.cpp`.
- app_id `ede-writer`, desktop file `ede-writer.desktop` ("Writer", Office), icon `x-office-document`.

## Pending

- Printing has no choice of printer, pages or copies.
- Export and Print wait for gnuplot.
- The preview does not scroll with the text, except at the end.
- Changes made to a CSV file by another program are seen on F5, on saving or on the next key.
- Closing while a chart is being drawn waits for gnuplot (at most 10 s for each chart).
- Word wrap, the preview and the window size are not remembered.
- No manual in EDE's help.

## Tests

- `ctest`: `format`, `export`.
- ⬜ On the real screen: test 6.46 of `docs/pending-tests.md`.

## Rules

- "Less is more": plain text Markdown and nothing else.
- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
