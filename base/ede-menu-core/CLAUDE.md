# ede-menu-core

The reader of the XDG menu (static library `ede::menu`): what the start menu applet shows and
what `ede-menu-edit` edits. Taken out of `ede-applet-start-menu` on 2026-12-23. GPL (it comes
from the EDE menu code of Sanel Zukan), so it is not part of edelib, which is LGPL.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))

## Build

`tools/build.sh ede-menu-core` from the root of `ede`.

## Specification

- `xdg_menu_load()` gives the FLTK menu of the applet (`xdg_menu_to_fltk_menu`); `xdg_menu_tree()`
  gives the same menu as data, with the hidden entries, the empty menus and the categories of each.
- Between two files with the same id the one of the user directory wins, then the first of
  `$XDG_DATA_DIRS`.
- Its messages have their own catalogue (`Tr.h`, `locale/`), as it lives inside other programs.
- `menu_spec_dump` (`cmake --build ... --target menu_spec_dump`) prints the menu; `tests/spec`
  is the test suite of the menu specification, not run by `ctest` (it needs adapting).

## Pending

- No `<Merge*>`, `<Move>`, `<Layout>` or `<LegacyDir>`, no menu files of the user
  (`$XDG_CONFIG_HOME/menus`).

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
