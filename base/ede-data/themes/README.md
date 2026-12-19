# EDE themes

A theme is a folder with a `theme.conf`. Choosing it in `ede-appearance` writes
all its values at once. Nothing in a theme is copied from elsewhere: it only
names things that are installed on their own (icon themes, styles).

Installed in `share/ede/themes/<name>/`; a user can add their own in
`~/.local/share/ede/themes/<name>/`, which wins over the system ones.

## theme.conf

INI file, `#` starts a comment, every key is optional.

| Group | Key | Writes | Notes |
|---|---|---|---|
| `Theme` | `Name` | | shown in the list |
| `Theme` | `Scheme` | `Fltk/Scheme` | `none`, `gtk+`, `gleam`, `plastic` or `oxy` |
| `Theme` | `IconTheme` | `Net/IconThemeName` | name of an installed icon theme |
| `Colors` | `Background` | `Fltk/Background` | `#rrggbb` |
| `Colors` | `TextBackground` | `Fltk/Background2` | `#rrggbb` |
| `Colors` | `Text` | `Fltk/Foreground` | `#rrggbb` |
| `Frame` | `ActiveBackground` | `decoration.active_bg` | own compositor only |
| `Frame` | `ActiveText` | `decoration.active_fg` | own compositor only |
| `Frame` | `InactiveBackground` | `decoration.inactive_bg` | own compositor only |
| `Frame` | `InactiveText` | `decoration.inactive_fg` | own compositor only |

The wallpaper is not part of a theme by default: it is the user's own choice
(`ede-desktop-conf`). A later `Wallpaper` key may be offered as an option.

## Not here

- Icon themes: `../icon-themes/`.
- Wallpapers: `../wallpapers/`.
- The 17 window themes of EDE 1 live in `artwork/ede-themes` (parked).
