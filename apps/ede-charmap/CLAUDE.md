# ede-charmap

Character and emoji map (catalogue no. 31): find any character or emoji by name, code or group,
and copy it. New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- system libraries: fontconfig, pugixml
- at run time: `unicode-data` (the characters; without it the window says so and only shows
  the recently used ones),
  `unicode-cldr-core` (names and keywords in the user's language; without it only the English
  Unicode names) and a colour emoji font (`fonts-noto-color-emoji`).

## Build

`tools/build.sh ede-charmap` from the root of `ede`; tests with `--tests`.

## Specification

- `core/chars.{h,cpp}`: reads `UnicodeData.txt`, `Blocks.txt`, `emoji/emoji-test.txt` and the
  CLDR annotations; search, skin tones, the recent list. No window; tested by
  `tests/test_chars.cpp`. `EDE_UNICODE_DIR` moves the data (default `/usr/share/unicode`).
- Left: "Recently used", the groups of emoji and the Unicode blocks (block names in English:
  no data translates them). Centre: the grid; only characters that an installed font can draw
  (fontconfig), or the chosen font. Below: a large view, name, code points, UTF-8 and HTML,
  and "Text to copy".
- Search: every word in the name or keywords (local or English), without accents; also
  `U+20AC`, `20AC` or a pasted character. Letters have only their English Unicode name (CLDR
  names emoji and symbols).
- Click chooses; double click, Enter or Space add to "Text to copy". "Copy" or Ctrl+C copy
  that text, or the chosen character when it is empty. Ctrl+F goes to the search; Escape
  empties it, then closes.
- The recent ones (48) are in `$XDG_DATA_HOME/ede/charmap-recent`. No settings. One instance.
- The grid is an `Fl_Table` with `fl_accessible_table`, so a screen reader reads each name.

## Pending

- No window size or font kept between runs. No manual in EDE's help. Its own GitHub
  repository is not created.

## Tests in the VM

- ⬜ Test 6.34 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
