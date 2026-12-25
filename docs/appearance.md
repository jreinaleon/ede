# Appearance: where each piece lives

Status: map of 2026-12-19. Themes are new; `ede-appearance` lists them and fills its controls (branch `claude/themes`, not tested on screen).

| Piece | Data | Code that applies it | Setting |
|---|---|---|---|
| Themes (all of the below at once) | `base/ede-data/themes/<name>/theme.conf` | `ede-appearance` (`Theme.cpp`) | writes the settings below |
| FLTK style (`base`, `plastic`, `gtk+`, `gleam`, `oxy`; the list comes from `Fl_Scheme::names()`) | inside FLTK (`base/ede-fltk` builds it) | `ede-core` `src/Window.cpp` (`Fl::scheme()`) | `Fltk/Scheme` in `ede-settings.conf` |
| Rounded corners: controls, menus, popups, panel | | `ede-core` `src/Rounded.cpp` | `theme.rounded`, `theme.rounded_menus`, `_popups`, `_panel` |
| Rounded corners of the window frames | | `ede-compositor` `src/decor.c` | `decoration.rounded` |
| Widget colours | | `ede-core` `src/Window.cpp` | `Fltk/Background`, `Fltk/Background2`, `Fltk/Foreground` |
| Font size | | `ede-core` `src/Window.cpp` | `Fltk/FontSize` |
| Icon theme | `base/ede-data/icon-themes/` (`edeneu`, `edeneu-svg`); Papirus from the system | `ede-core` `IconTheme`, `IconLoader` | `Net/IconThemeName` |
| Window frames (own compositor) | | `ede-compositor` | `decoration.*` in the database (`ede-core/data/defaults.sql`) |
| Wallpaper | `base/ede-data/wallpapers/` | `ede-desktop` (`Wallpaper.cpp`) | `desktop.wallpaper*` in the database |
| Window themes of EDE 1 | `artwork/ede-themes` (parked, unused) | none | none |

Programs that change them: `ede-appearance` (style, colours, font, icons, frames)
and `ede-desktop-conf` (wallpaper and icons of the desktop).

Not supported: GTK and Qt themes. All EDE programs are FLTK; they are not read.

Decisions: a theme does not change the wallpaper by default (it is the user's
content). Themes name icon themes and styles; they do not copy them.
