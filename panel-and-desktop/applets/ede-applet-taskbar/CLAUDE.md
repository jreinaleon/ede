# ede-applet-taskbar

Taskbar with wlr-foreign-toplevel: all the windows (EDE is Wayland only: there is no XWayland).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Excludes ede-panel, ede-desktop and ede-notify-daemon. Icon of the .desktop of the app_id (cached), else the app_id, else the generic one.
- Buttons of 175 px at most and titles with "…".
- Shows the windows of all workspaces (Jose's decision); the compositor can limit the list to the workspace shown (`window.taskbar_all_workspaces`, 8.1.5).

## Pending

- "Current desktop only" option in the applet (the compositor already supports it).
- Group by app_id; filter by output.

## Tests in the VM

- ✅ Buttons, activate, minimise, restore, close, EDE icons.
- 🔶 Maximum width of 175 px and "…".
- ✅ Right-click menu.
- ✅ Window of another workspace: does it switch workspace?

- ✅ (2026-12-19, branch `claude/menu-fltk14-migration`) The window menu (Restore, Minimize, Maximize, Close) with its icon on Close.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Menu or Shift+F10 open the menu of the focused window button.
- Right clicks on its child widgets are its own (`EDE_PANEL_APPLET_OPTION_RIGHT_CLICK`); elsewhere they open the panel menu.
