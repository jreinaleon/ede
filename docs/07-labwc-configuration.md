# EDE Desktop 3.0 — labwc configuration

> **Frozen (Jose, 2026-12-17).** The labwc session is no longer maintained: the own compositor `ede-compositor` replaces labwc (decision D0 in `08-compositor.md`) and has its own dialogs (`ede-input-conf`, `ede-shortcuts-conf`, the window frames in `ede-appearance`). This document is kept as a record of how the labwc session was configured, until it is decided whether to delete that session (`ede-session`: `startede-labwc`, `rc.xml`, `menu.xml`, theme; `edelib/LabwcSession.h`). Translated to English on 2026-12-17.

Where the compositor's configuration is, what the official labwc tool changes and what is left for EDE, to avoid duplicating work. Reviewed on 2026-12-15 with labwc 0.8.3 and labwc-tweaks 0.2.0.

## 1. Where it is configured

| What | Where | Who writes it |
|---|---|---|
| EDE's configuration (desktops, shortcuts, window rules, placement, theme) | `ede-session`: `rc.xml`, `menu.xml`, `autostart.in` → `PREFIX/etc/xdg/labwc/` | the package (not touched by hand) |
| Theme of EDE's decorations | `ede-session`: `themerc` → `PREFIX/share/themes/EDE/labwc/` | the package |
| User settings | `~/.config/labwc/rc.xml` | labwc-tweaks, or by hand |
| User variables (keyboard, cursor) | `~/.config/labwc/environment` | labwc-tweaks and `ede-keyboard-conf` (`edelib/LabwcSession.h`) |
| Session environment (PATH, XDG_*, keyboard from `/etc/default/keyboard` if there is no other) | `ede-session`: `startede-labwc` | the package |
| Colours, style and font of FLTK, icon theme | `~/.config/ede/ede-settings.conf` | `ede-appearance` (not labwc's) |

- labwc looks first in `~/.config/labwc` and then in `XDG_CONFIG_DIRS` (EDE adds `PREFIX/etc/xdg`). **By default it reads only the first `rc.xml` it finds.** `startede-labwc` starts it with **`--merge-config`** (since 2026-12-15): it reads the system file and then the user's, and the user's values win. Without that option any `~/.config/labwc/rc.xml` — also the one labwc-tweaks creates the first time, which only holds `<core></core>` — overrode the whole EDE configuration.
- Placement of new windows: `cascade` (the first centred, the next ones shifted). With `automatic` (minimum overlap) dialogs came out at the top left with an empty desktop. In labwc 0.8.3 there is no way to centre only the dialogs.

## 2. labwc-tweaks

The official graphical configuration tool of labwc (Qt6, libxml2, glib2). It writes only to `~/.config/labwc/rc.xml` and `~/.config/labwc/environment` (or `LABWC_CONFIG_DIR`); if there is no `rc.xml` it creates an almost empty one. Settings it manages (list taken from the code, `src/`):

- **Appearance (labwc theme):** theme name, corner radius, shadows, buttons and layout of the title bar, showing the title, decoration of maximised windows, keeping the border, fallback icon of applications, icons in menus.
- **Behaviour:** placement policy, focus (follow the mouse, raise on focus and its delay), snapping to edges and corners, resistance, resizing (corner area, content, minimum area), primary selection, default decoration, gap, magnifier, desktops.
- **Mouse and touch:** libinput per device (speed, acceleration, natural scrolling, tap to click, left-handed, disable while typing…).
- **Keyboard:** repeat, num lock, layout scope, and layout, variant and options with `XKB_DEFAULT_*` in `environment`.
- **Cursor:** `XCURSOR_THEME` and `XCURSOR_SIZE` in `environment`.
- **Keyboard shortcuts** (`keybind` editor).
- **Output:** adaptive sync, tearing, enabling outputs when they are connected, reusing the mode, persistent Xwayland.

Package in Debian 13: **not checked**.

## 3. What EDE does and what not to duplicate (under labwc)

- **Do not duplicate in EDE** what labwc-tweaks already does: decoration theme, window behaviour, mouse and touch, keyboard repeat, cursor and shortcuts. EDE could launch labwc-tweaks from `ede-conf` (its `.desktop`) instead of writing dialogs of its own.
- **Already compatible:** `ede-keyboard-conf` writes `XKB_DEFAULT_LAYOUT` in the same `environment` as labwc-tweaks and asks labwc to reload; both can be used.
- **EDE only** (labwc-tweaks does not touch it): colours, style and font of the FLTK programs and the icon theme (`ede-appearance`), desktop background and icons (`ede-desktop-conf`), panel and applets, screensaver and lock, time, preferred applications.
- The questions that were left open (whether the labwc theme is chosen with labwc-tweaks or integrated into `ede-appearance`, whether to ship labwc-tweaks) are **closed by the freeze**: nothing more is done for labwc.
