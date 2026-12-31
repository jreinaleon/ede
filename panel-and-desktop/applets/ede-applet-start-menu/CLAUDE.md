# ede-applet-start-menu

XDG start menu (and the ede-applications.menu menu with its .directory files).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- ede-menu-core: the reader of the menu (find_package(ede-menu-core))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Reads $XDG_CONFIG_DIRS/menus/${XDG_MENU_PREFIX}applications.menu; respects NoDisplay, Hidden, OnlyShowIn/NotShowIn, TryExec.
- Super opens the menu (FL_SHORTCUT, with any panel focus; Super with any focus is still to do in the compositor, see `ede/docs/08-compositor.md`). It closes on a click outside (FLTK patch 0002). Since 8.1.7 its popup stays inside the free area and does not cover the panel.
- Without XDG_MENU_PREFIX=ede- the menu is empty.
- A .desktop file with the same id in several application directories shows once: the one of the user directory wins, then the first directory of $XDG_DATA_DIRS (`desktop_entry_list_remove_duplicates`, sorted by id and then by scan order).
- A `Terminal=true` entry is started as `ede-launch <file>`, which opens a terminal.
- The menu is read again 5 seconds (`MENU_UPDATE_TIMEOUT`) after the last change of a `.desktop` file in an application directory.

## Pending

- Item tooltips (the comment of each `.desktop` file) were removed in the move to FLTK 1.4 menus (branch `claude/menu-fltk14-migration`, 2026-12-19): FLTK 1.4 has no tooltip per menu item. Decide whether to show them another way.
- Mixed languages (Name[es] or translate; parked).
- Icons missing in the theme for some entries.
- Search (optional).

## How to test

- The reader and its tests are in `base/ede-menu-core`.

## Tests in the VM

- ✅ Opens, submenus, closes on a click outside, Settings submenu.
- ✅ Every entry launches its program.
- ✅ (2026-12-21) Super opens the menu with a window focused; arrows and Escape work.
- ✅ No entry twice with the install prefix twice in XDG_DATA_DIRS (duplicates seen on 2026-12-20, fixed in the id sorter).

- ⬜ (2026-12-19, branch `claude/menu-fltk14-migration`) The menu opens with an icon on each item, submenus close as before, and every entry launches its program.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Enter, Space or Down open the menu when the button has the keyboard focus.
- The button is redrawn when the menu closes with nothing chosen (2026-12-31): it stayed drawn pressed after a second quick click on it.

- The menu opens against the left edge of the screen when the applet is beside it (2026-12-23, Jose).
