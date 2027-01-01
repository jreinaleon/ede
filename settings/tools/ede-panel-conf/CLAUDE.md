# ede-panel-conf

Settings of the panel of EDE: applets, order, screen edge, width and hiding.

Component of EDE Desktop 3.0 (Wayland, own compositor `ede-compositor`, patched FLTK 1.4, C++23).
Common rules (guidelines, repository list, test order) are in the repo `jreinaleon/ede`, folder `docs/`.
Everything that goes to GitHub is in English (documents, code, comments, commits).

## Depends on

- ede-core (edelib: `Db`, `ForeignCallback.h`, `ToolBar.h`, `single_instance()`)
- ede-panel (its SDK, `Applet.h`, for the side of each applet)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build && cmake --install build
```

## Specification

- "Applets" tab: left and right side of the panel as two lists from left to right, a tick per applet, "Move up"/"Move down". An applet stays on its side (it is compiled into it). The list comes from `PREFIX/share/ede/panel-applets`; names configured but not installed are kept (`PanelApplets.h`, `ctest`). A switched-off applet of the left side is listed before the window list (it takes the free space), and the quick launch right after the menu button (2026-12-31). Applets the running panel says it is not showing (`$XDG_RUNTIME_DIR/ede-panel-hidden`) are marked "(hidden)", and "Move up"/"Move down" go past them and past switched-off ones (2026-12-31).
- "Virtual desktops" (1 to 4, same tab): `workspace.count`, saved and sent to the compositor (`compositor_setting_set`) only when changed; greyed out without the EDE compositor.
- "Position" tab: `panel.position`, `panel.width`, `panel.autohide`, `panel.hidden_size` (pixels of the hidden panel left on the screen, 1 to 20; greyed out without automatic hiding), `panel.hidden_color` (their colour, chosen with the FLTK colour chooser), `panel.hider` (greyed out with automatic hiding).
- Apply saves in the database only what differs from the package (the rest is unset) and sends the foreign callback `ede-panel-config`: the panel reads it all again.
- Titles of the applets are a table in `ede-panel-conf.cpp`: add the new ones there; others show their file name.
- Opened from the panel's right-click menu, `ede-conf` and the start menu. Single instance.

## Tests on the real screen

- ⬜ All of it (`ede/docs/pending-tests.md`, 3.13 to 3.16).

## Rules

- Comments and commit messages in English. Wayland only. Platform: Debian sid.
- Update this file in the same commit when the state or the pending list changes.

- A check box sets `panel.dropdown` (only three applets beside the clock, the rest in a drop-down; 2026-12-23).
