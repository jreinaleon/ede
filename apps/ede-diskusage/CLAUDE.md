# ede-diskusage

The disk usage analyzer of EDE: what takes the space of a folder or of the whole disk
(catalogue no. 21). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `ede-launch` to open a folder in the file manager.

## Build

`tools/build.sh ede-diskusage` from the root of `ede`; tests with `--tests`.

## Specification

- `core/scan.{h,cpp}` reads the folders (own traversal with `openat`, no `du`); no window in
  it; tested by `tests/test_scan.cpp`.
- Sizes are the blocks used on the disk, as `du`: a file with several names counts once,
  links are not followed, another filesystem is shown as "another disk" and not measured
  (entering it scans it; btrfs subvolumes appear so too).
- Each folder keeps its 200 largest files; the rest are one entry, to bound the memory.
- The scan runs in a thread, shows its progress and can be stopped (Stop or Escape). The
  window never waits for that thread, so a server that does not answer does not hang it.
- `ede-diskusage [FOLDER]`; with no folder, the home folder. Buttons: home, whole disk (`/`),
  choose folder, up (above the start of the scan it scans the folder above), scan again.
- List: name, size, share of the folder shown (with a bar), files; the largest first. Enter,
  Right or double click enters; Backspace or Left goes up.
- Rings: the folder shown in the middle and four levels around it, the angle being the share.
  A click enters a folder or shows a file in the list; a click in the middle goes up.
  Pieces under one degree are not drawn.
- Right button, Menu key or Shift+F10: open the folder, copy the path (also Ctrl+C).
- It changes nothing on the disk (no deleting: EDE has no trash yet).

## Pending

- The list is sorted only by size; no search; no apparent size.
- The rings have no names for screen readers (the list has the same information).
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.25 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
