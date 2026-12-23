# ede-menu-edit

The menu editor of EDE (catalogue no. 19). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-menu-core (find_package(ede-menu-core)), which brings ede-core

## Build

`tools/build.sh ede-menu-edit` from the root of `ede`; tests with `--tests`.

## Specification

- Menus on the left, the entries of the chosen one on the right, as the start menu reads them
  (`xdg_menu_tree`); hidden entries too, marked, unless "Show hidden entries" is off.
- Hide and show; edit name, description, command, icon, menu and "run in a terminal"; new
  entry; restore an installed entry to how it came, or delete an own one.
- **Nothing of the system is touched**: a change is a copy with the same id in
  `$XDG_DATA_HOME/applications`; new entries are `userapp-<name>.desktop` there.
- A changed name or description is written also in the language in use. Only the fields that
  were changed are written; other keys and actions stay (comments of the file are lost).
- Moving to a menu replaces the categories that belong to any menu with the first one of the
  target's rules; "Other" removes them.
- A command whose program is not found is not accepted (the menu would not show the entry).
- `core/` (the changes to the files) has no window; `tests/test_menuedit.cpp` reads them back
  with the reader of the start menu.

## Pending

- No creating, renaming, hiding or reordering of menus themselves; entries are sorted by name.
- An entry whose program is not installed, or with OnlyShowIn without EDE, is not listed.
- A program path with spaces (quoted in `Exec`) is not accepted.
- No drag and drop, no manual in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- ⬜ On the real screen (Debian sid): hide, edit, move, add, restore and delete, and see the
  start menu change a few seconds later.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
