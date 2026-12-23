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

- Applets in PREFIX/share/ede/panel-applets/*.so; order in the `panel.applets` key of `Db` (default in `ede-core/data/defaults.sql`; the code no longer has a list). Configuration migrated to `Db` (2026-12-16): `panel.position`, `panel.width`, `panel.hider`, `panel.applets`; `save_config()` stores the position in the user database.
- Left/right alignment; RESIZABLE_H for the one that takes the free space (taskbar); a hidden applet or one with width ≤ 0 takes no room.
- Applets do not use symbols of the panel: they ask for a new layout with EDE_PANEL_APPLET_RELAYOUT() (event EDE_PANEL_EVENT_RELAYOUT).
- Escape never closes the panel. Click: if Fl::belowmouse() is the panel, the applet is found by position.
- Hider: the margin comes from the width the compositor configures. If the compositor closes the layer, it is created again on another output. SIGTERM through a self-pipe.
- With no output (a console switch with wlroots 0.19 or later removes them) the panel waits for one and does not take the size of the whole screen; the compositor answers a size of 0 on a non-anchored axis with the protocol error `invalid_size`, so the panel never asks for it (`claude/panel-no-output`, passed on the real screen).

## Pending

- Folding with the Hider and then changing the resolution can leave a margin larger than the output.
- After the Hider the surface gets no "enter" until the mouse moves.
- Tooltips per menu item (FLTK does not support them).

## How to test

- Headless on `ede-compositor` (grim for screenshots, vinput for the input, ASan/UBSan with a separate prefix).

## Tests in the VM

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
