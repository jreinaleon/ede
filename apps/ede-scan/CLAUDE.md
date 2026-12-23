# ede-scan

The scanner program of EDE: scans pages and saves them as PDF, PNG or JPEG (catalogue no. 37).
New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- libjpeg, libpng, zlib
- at run time: `scanimage` (package `sane-utils`); `sane-airscan` for network scanners. Without
  `scanimage` the window opens and says what is missing.

## Build

`tools/build.sh ede-scan` from the root of `ede`; tests with `--tests`.

## Specification

- The scanners are listed with `scanimage -f` (cameras, the `v4l` backend, are left out) and the
  chosen one is asked for its options with `scanimage -A`, again when the source changes. What
  the scanner does not offer is not shown or not sent.
- Choices: source, colour mode, resolution and paper size (the whole glass, A4, Letter, A5,
  photo 10x15, those that fit). It starts with colour, 300 dpi and A4 where possible.
- "Scan" adds a page; a source named ADF or feeder reads every sheet (`--batch`). "Cancel" sends
  SIGINT, and kills after 10 s; sheets already read are kept.
- Pages can be seen, turned and removed. Closing with pages not saved asks first.
- "Save": PDF with all the pages at their real size (black and white pages as 1-bit, the rest as
  JPEG), or PNG or JPEG, one numbered file per page. Files are written aside and renamed; an
  existing file is only replaced after asking.
- Pages wait in `$XDG_CACHE_HOME/ede-scan/pages-*` and are removed on closing.
- What needs no window is in `core/` (`scan.{h,cpp}`: what is asked to `scanimage`;
  `save.{h,cpp}`: the files), tested by `tests/test_scan.cpp`, which also scans with SANE's
  `test` backend (skipped without it).

## Pending

- The last choices are not remembered between runs.
- No preview scan, area chosen with the mouse, brightness or contrast, page reordering or text
  recognition.
- A crash leaves its pages in the cache.
- Saving blocks the window while it writes.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ With a real scanner (USB and, if there is one, network): flatbed and feeder, the sizes on
  paper, cancel, save as PDF and open it, print it at 100 %.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
