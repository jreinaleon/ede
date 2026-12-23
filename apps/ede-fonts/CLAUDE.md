# ede-fonts

Font viewer (catalogue no. 32): see the installed fonts and font files, install and remove the
user's own. New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- system libraries: fontconfig, FreeType, Pango (pangocairo, pangoft2)

## Build

`tools/build.sh ede-fonts` from the root of `ede`; tests with `--tests`.

## Specification

- `core/fonts.{h,cpp}`: the installed families and faces (fontconfig; only TrueType and OpenType,
  the ones Pango can draw: no Type 1, bitmap or WOFF), the faces of one file,
  details from the name table (FreeType), install and remove. No window; tested by
  `tests/test_fonts.cpp` (skipped on a system with no TrueType font).
- `sample.{h,cpp}`: the sheet of a face. A Pango font map that knows only that file, with no
  fallback, so what is seen is the font itself, installed or not: name, alphabet (or the first
  characters of a symbol or foreign font) and the text at 10 to 72.
- Left: search and families. Right: style, sheet, "Text" to try other words, a summary (format,
  version, counts, size, path). "About font": designer, maker, copyright, license.
- `ede-fonts FILE...` shows those files, with "Install"; it is offered to open font files.
- "Install..." copies to `$XDG_DATA_HOME/fonts` and never replaces a different file of the same
  name. "Remove" only for files under that folder or `~/.fonts` (links out of them are not
  followed), asks first and lists every style the file holds. System fonts are never touched.
- "Copy name" copies the family. Ctrl+F goes to the search; Escape empties it, then closes.
  One instance without files. No settings.

## Pending

- The desktop's font is chosen in Appearance, not here. No list of all the characters of a face
  (that is `ede-charmap`, which chooses by family). No window size kept between runs. No manual
  in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- ⬜ Test 6.37 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
