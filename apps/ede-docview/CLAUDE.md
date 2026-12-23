# ede-docview

The document viewer of EDE: PDF files (catalogue no. 12). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- poppler-glib and cairo (`libpoppler-glib-dev`, `libcairo2-dev`)
- at run time, optional: `lp` of `cups-client` (printing), `ede-launch` (links to the web or to
  a mail address).

## Build

`tools/build.sh ede-docview` from the root of `ede`; tests with `--tests`.

## Specification

- Continuous view of the pages; fit width (at start), fit page, actual size, zoom (buttons,
  Ctrl+wheel, 10 % to 800 %), rotation, full screen, sharp on scaled screens.
- Outline at the side (F9), search (Ctrl+F, F3, Shift+F3), selection of text with the mouse
  (copy with Ctrl+C; also set as the selection that is being made, `Fl::copy(..., 0)`), links
  inside the document with "back" (Alt+Left), password of protected documents, drop of a file,
  reload (F5), properties, printing of all or some pages.
- poppler-glib, not MuPDF: MuPDF is AGPL-3.0 and EDE's programs are GPL-2.0-or-later (no move
  to GPL 3). Not poppler-cpp: it gives neither links nor where an outline entry points.
- `core/document.{h,cpp}` (the document) and `core/layout.{h,cpp}` (where pages go) have no
  window and are tested by `tests/test_document.cpp`, which makes its own PDF. `view.{h,cpp}`
  is the page widget, `ede-docview.cpp` the window.
- A link opens only `http`, `https` and `mailto` addresses, after asking. Programs are run
  without a shell or with the address quoted.
- A page is rendered with at most 24 million pixels; only the pages in sight are kept.

## Pending

- Only PDF: no PostScript, DjVu, EPUB or comic archives.
- No forms, no annotations, no list of attachments. Selection is by characters only (no double
  click on a word), and there is no middle-button paste test of it.
- Rendering runs in the window's loop: a very heavy page stops the window while it is drawn.
- The pages have no text for screen readers (`docs/accessibility.md`, A.6); menus and buttons do.
- The file is not reloaded by itself when it changes, and the place read is not remembered.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ✅ Headless (2026-12-23, Ubuntu 24.04, sway, `vinput`): open, fit width and page, zoom,
  rotate, scale 2, outline, search, F3, links inside and to the web (without `ede-launch`),
  back, selection and copy, printing with a stand-in `lp`, properties, password, damaged file,
  Spanish. ASan/UBSan: no errors.
- ⬜ On the real screen (Debian sid): a few real documents (large, scanned, with accents),
  "Open with" from the file manager, drop of a file, a real printer, a web link, Ctrl+wheel and
  the Ctrl shortcuts, middle-button paste of a selection.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
