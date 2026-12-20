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
| `Theme` | `FontSize` | `Fltk/FontSize` | whole number, 8 to 24 |
| `Colors` | `Background` | `Fltk/Background` | `#rrggbb` |
| `Colors` | `TextBackground` | `Fltk/Background2` | `#rrggbb` |
| `Colors` | `Text` | `Fltk/Foreground` | `#rrggbb` |
| `Frame` | `ActiveBackground` | `decoration.active_bg` | own compositor only |
| `Frame` | `ActiveText` | `decoration.active_fg` | own compositor only |
| `Frame` | `InactiveBackground` | `decoration.inactive_bg` | own compositor only |
| `Frame` | `InactiveText` | `decoration.inactive_fg` | own compositor only |
| `Frame` | `TitleHeight` | `decoration.title_height` | 16 to 64; own compositor only |
| `Cursor` | `Size` | `cursor.size` | 8 to 128; own compositor only |

The wallpaper is not part of a theme by default: it is the user's own choice
(`ede-desktop-conf`). A later `Wallpaper` key may be offered as an option.

## Themes installed

| Theme | Colours from | Licence of the palette |
|---|---|---|
| `default-light`, `default-dark` | the EDE defaults (`dark` is a plain dark grey chosen for EDE) | EDE |
| `nord` | Nord, https://github.com/nordtheme/nord | MIT |
| `dracula` | Dracula, https://github.com/dracula/dracula-theme | MIT |
| `solarized-light`, `solarized-dark` | Solarized, https://github.com/altercation/solarized | MIT |
| `gruvbox-light`, `gruvbox-dark` | Gruvbox, https://github.com/morhetz/gruvbox | not confirmed: its source file states none |
| `catppuccin-latte`, `catppuccin-mocha` | Catppuccin, https://github.com/catppuccin/palette | MIT |
| `high-contrast-dark`, `high-contrast-light` | EDE (accessibility): black and white, contrast of at least 7:1, plain style, text 16, title bar 32, cursor 48 | EDE |

Only the colour values come from those palettes; a theme does not copy any of their files.
Where the palette's own pair was too faint for a title bar, another colour of the same
palette (or white) was used, so that the title text has a contrast of at least 4.5 (3 when
inactive). The new themes do not set an icon theme, so they leave the current one.

## Not here

- Icon themes: `../icon-themes/`.
- Wallpapers: `../wallpapers/`.
- The 17 window themes of EDE 1 live in `artwork/ede-themes` (parked).
