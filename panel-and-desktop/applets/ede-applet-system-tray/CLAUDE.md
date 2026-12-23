# ede-applet-system-tray

StatusNotifierItem tray: watcher, host and dbusmenu menus.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- sdbus-c++ ≥ 2.0 (Debian sid package), through `ede::edelib_dbus`; D-Bus is driven from the FLTK loop with `edelib::SdbusFltk` (no thread)
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Watcher org.kde.StatusNotifierWatcher (or host if there is already one); icon from IconName or IconPixmap; Passive hidden.
- Left click Activate, middle SecondaryActivate, right click the com.canonical.dbusmenu menu or ContextMenu.

## Pending

- IconThemePath with SVG; AttentionIconName.
- Wheel → Scroll.
- LayoutUpdated with the menu open.

## How to test

- Simulated item (tests/sni-item.py) on a private session bus.

## Tests in the VM

- ⬜ nm-applet --indicator or another real one: icon, menu and click.
- ⬜ Empty, it takes no room.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Items take the keyboard focus (Enter or Space: activate; Menu or Shift+F10: menu) and are named for screen readers.
- Right clicks on its child widgets are its own (`EDE_PANEL_APPLET_OPTION_RIGHT_CLICK`); elsewhere they open the panel menu.
