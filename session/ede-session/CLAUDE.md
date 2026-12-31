# ede-session

EDE session: `startede-compositor` (own compositor, `ede-compositor`), `ede-session-autostart` (the session programs) and, **frozen** since 2026-12-17, the labwc session (`startede-labwc`, autostart, `rc.xml`, `menu.xml` and the EDE labwc theme).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-desktop
- ede-panel
- ede-notify-daemon
- ede-autostart

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- **Own compositor session (8.1.7):** `startede-compositor` sets PATH and XDG_* of the prefix (both it and `ede-session-autostart` add a directory only if it is not already in the list, so the prefix never appears twice), `XDG_CURRENT_DESKTOP=EDE`, `FLTK_BACKEND=wayland`, `BROWSER=ede-browser` (sensible-browser and xdg-open go to ede-launch, which says when no browser is installed) and, in a VM, `WLR_RENDERER=pixman`, removes `DISPLAY`/`WAYLAND_DISPLAY`, starts a session bus with `dbus-run-session` if there is none, sends the compositor log to `~/.local/state/ede/compositor.log` and does `exec ede-compositor --applier ede-compositor-apply -- ede-session-autostart`. The keyboard, shortcuts, pointer and window frames come from the database (`ede-compositor-apply`), not from `/etc/default/keyboard` or labwc files. `ede-session-autostart` puts `WAYLAND_DISPLAY` and `XDG_CURRENT_DESKTOP` in the D-Bus activation environment (services started by D-Bus need the display), starts `ede-keyring-prompt` (the password dialog of the keyrings, instead of GNOME's), starts the polkit agent if the system has one and none is running, `ede-desktop`, `ede-panel`, `ede-notify-daemon`, `ede-removable-media`, `ede-updates --watch`, `ede-alarms --watch`, `ede-idle` and `ede-autostart`, with the logs in `$XDG_RUNTIME_DIR`. Display manager entries: `share/wayland-sessions/ede.desktop` (compositor) and `ede-labwc.desktop` (frozen). Log out: `ede-shutdown` sends `exit` to the compositor.

- **Autologin without a display manager:** `ede/tools/autologin.sh [--prefix DIR] [--user NAME]` adds a drop-in for `getty@tty1` (`agetty --autologin`) and a marked block in `~/.bash_profile` (or `~/.profile`) that runs `startede-compositor` on tty1 only, without `exec` (if the compositor fails or the user logs out, tty1 falls back to a shell instead of looping), skipped inside a Wayland session or with `EDE_NO_AUTOSTART=1`. `--remove` undoes both. In the VM: `tools/autologin.sh --prefix ~/ede-work-v2/install`.

- **labwc session (FROZEN, 2026-12-17):** it is no longer maintained or tested; the code stays until Jose decides to delete it. It is described in `ede/docs/07-labwc-configuration.md`. `startede-labwc` sets PATH and XDG_* of the prefix, `XDG_CURRENT_DESKTOP=EDE`, `XDG_MENU_PREFIX=ede-`, `FLTK_BACKEND=wayland`, the keyboard of `/etc/default/keyboard` if there is no `XKB_DEFAULT_*`, `WLR_RENDERER=pixman` in a VM, and starts labwc with `--merge-config` (the system `rc.xml` first, then the user's, whose values win). The EDE configuration (`rc.xml`, `menu.xml`, `autostart.in`, `themerc`) is installed in `PREFIX/etc/xdg/labwc` (the theme in `PREFIX/share/themes/EDE/labwc`). `rc.xml`: 4 desktops, shortcuts, skipTaskbar for the EDE windows, `cascade` placement.

## Pending

- Test on the real screen: `startede-compositor` from tty1 (also through `tools/autologin.sh` at boot) and from a display manager; the polkit agent (with no agent installed in the VM nothing is started).
- Decide when the frozen labwc files are deleted.

## How to test

- Only the VM (`ede-sid`) is reliable for the session scripts.

## Tests in the VM

- ⬜ Autostart of `~/.config/autostart` and `/etc/xdg/autostart` (OnlyShowIn/NotShowIn/Hidden).
- ⬜ Resolution change on the fly: desktop and panel adapt.
- ⬜ Spanish keyboard in all windows and in the lock screen.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

- **Graphical login (2026-12-21):** `session/ede-greeter` (greetd). `startede-compositor` reads `/etc/default/locale` when `LANG` is empty, because greetd does not. The autologin of `tools/autologin.sh` is removed on `ede-sid`.

- `ede-session-autostart` runs `ede-accessibility-conf --screen-reader session`, which starts Orca if it was left on (2026-12-23).
