# ede-panel

Panel: a layer-shell top layer anchored at the bottom, loading of .so applets, Hider, and the applet SDK (Applet.h, AppletHover.h, find_package(ede-panel-sdk)).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-fltk
- ede-data

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Applets in PREFIX/share/ede/panel-applets/*.so; order in the `panel.applets` key of `Db` (default in `ede-core/data/defaults.sql`, 14 applets; the code has no list). The left side is written from the left, the right side from the right edge. Keys: `panel.position`, `panel.width`, `panel.hider`, `panel.autohide`, `panel.hidden_size`, `panel.hidden_color`, `panel.dropdown`, `panel.applets`. The panel only reads them; `ede-panel-conf` writes them.
- Live reload (2026-12-23): the foreign callback `ede-panel-config` makes `Panel::apply_config()` hide the surface, read the settings, create and destroy applets (`AppletManager::set()`; the others are moved, not created again) and show it, so every applet gets FL_HIDE and FL_SHOW. It waits while a menu is open. The library of a removed applet stays loaded until the panel quits. An applet is created with the panel as its current group (the window list needs its parent in the constructor) and its destructor must remove every timeout, fd and callback it added.
- Automatic hiding (`panel.autohide`): no exclusive zone; after 0.75 s with no pointer, popup, grab or keyboard use the surface gets a negative margin that leaves `panel.hidden_size` pixels (1 to 20, default 4) at its edge, painted in `panel.hidden_color` (`#000080` by default) so it can be seen and hit (also in a VM window). The pointer on it, Ctrl+Alt+Tab or Super (start menu) bring it back. The fold button is hidden meanwhile.
- A click on the panel or its menu first closes the applets' popups (`close_popups()`, 2026-12-31): the menu hung from the open popup and came up far away.
- A right click, or the Menu key, opens "Panel settings..." (`ede-panel-conf`). An applet with `EDE_PANEL_APPLET_OPTION_RIGHT_CLICK` keeps its right clicks, on its child widgets if it is a group (window list, tray, quick launch, volume, network, Bluetooth, removable devices, updates); until 2026-12-23 the menu took them from the last five.
- Drop-down (`panel.dropdown`, off by default, `DropDown.cpp`): on the right side, only three applets with something to show (wider than 1, an empty tray is 1) stay, counted from the edge; the rest go, in a column, into a second layer surface opened by an arrow beside the third. `EDE_PANEL_APPLET_OPTION_KEEP` (clock, keyboard layout) is neither counted nor moved. The widgets are reparented, so an applet must not take its parent for the `Panel` (only the Hider does). While it is closed they get FL_HIDE and stop refreshing. It closes by the arrow, Escape, a click elsewhere on the panel, or 2 s without pointer or popup.
- Left/right alignment; RESIZABLE_H for the one that takes the free space (taskbar); a hidden applet or one with width ≤ 0 takes no room. After each layout the names of the applets with nothing to show go to `$XDG_RUNTIME_DIR/ede-panel-hidden`, one per line, for `ede-panel-conf` (2026-12-31). The height it covers at the top or bottom goes to `$XDG_RUNTIME_DIR/ede-panel-area` for `ede-desktop` (2026-12-31).
- Applets do not use symbols of the panel: they ask for a new layout with EDE_PANEL_APPLET_RELAYOUT() (event EDE_PANEL_EVENT_RELAYOUT).
- Escape never closes the panel. Click: if Fl::belowmouse() is the panel, the applet is found by position.
- Hider: the margin comes from the width the compositor configures. If the compositor closes the layer, it is created again on another output. SIGTERM through a self-pipe.
- With no output (a console switch with wlroots 0.19 or later removes them) the panel waits for one and does not take the size of the whole screen; the compositor answers a size of 0 on a non-anchored axis with the protocol error `invalid_size`, so the panel never asks for it (`claude/panel-no-output`, passed on the real screen).

## Pending

- Automatic hiding with screens one above another: the hidden part of the panel may show on the other screen. Tried headless on sway and `ede-compositor`.
- Folding with the Hider and then changing the resolution can leave a margin larger than the output.
- After the Hider the surface gets no "enter" until the mouse moves.
- Tooltips per menu item (FLTK does not support them).

## How to test

- Headless on `ede-compositor` (grim for screenshots, vinput for the input, ASan/UBSan with a separate prefix).

## Tests in the VM

- ⬜ Settings window, live changes, automatic hiding and the right-click menu (`ede/docs/pending-tests.md`, 3.13 to 3.16).

- ✅ At the bottom, full width, reserved zone.
- ✅ Hider (fold) and that it receives the mouse again; also at scale 1.5.
- ⬜ Super and Escape after another window has taken the focus.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Translations of the applets (2026-12-21)

`ede_panel_applet()` gives each applet its own gettext domain, `ede-applet-<name>` (the project name), built from `<applet>/locale/*.po`; `AppletManager` binds it from the file name (`start_menu.so` -> `ede-applet-start-menu`) to the panel's locale directory before loading the module. `POTFILES` adds to the applet's `potfile` other sources with texts of the same domain (the dialog of `ede-applet-weather`).

## Keyboard and screen readers (2026-12-23)

- Ctrl+Alt+Tab gives the panel the keyboard; Tab moves between its controls and Enter or Space presses them (each applet's `CLAUDE.md`).

## Rounded corners (2026-12-25)

`Panel` inherits `edelib::RoundedPanel` (`theme.rounded_panel`) and `DropDown` `edelib::RoundedPopup` (`theme.rounded_popups`); an applet with a popup window inherits `RoundedPopup` too (clock, volume, brightness, weather).
