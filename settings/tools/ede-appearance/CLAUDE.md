# ede-appearance

Colours, FLTK style, font size, icon theme and rounded corners (`theme.rounded`, `theme.rounded_menus`, `theme.rounded_popups`, `theme.rounded_panel`, off by default; `edelib/Rounded.h` in ede-core; the frames group has `decoration.rounded`) in the `theme.*` keys of the database, and (with the EDE compositor) the window frames (the "Window frames" group: title bar colours and height, written to the database); the EDE programs that are open apply it at once.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-data

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- **Themes** (2026-12-19): the "Theme:" choice lists the folders `<data dir>/ede/themes/<name>/theme.conf` (user first, then the system ones; format in `ede-data`, `themes/README.md`). Choosing one only fills the controls (style, icon theme, colours and, with the own compositor, the frame colours); what the theme does not say stays as it is, and nothing is saved until Apply or OK. A theme can also carry the font size, the title bar height and the cursor size. The first entry, "(current settings)", does nothing. With the own compositor there is a "Cursor size" list (`cursor.size`) under the title bar height, with the sizes the cursor theme has images of (`edelib::cursor_theme_sizes`; a stored size that is not one of them is listed too). Accessibility: `docs/accessibility.md` in `ede`. The reader is `Theme.cpp`; its test, `tests/theme_test.cpp`, needs no FLTK (`ctest`).
- The list of styles comes from `Fl_Scheme::names()`; the plain one is called `base` there and is still saved as `none`.

## Tests in the VM

- ⬜ The four "rounded" boxes and the one of "Window frames": tick and press Apply; each part is rounded and, unticked, square again.
- ✅ (8.1.7) "Window frames" group (own compositor only): change the colours and the height of the title bar; the open windows are redrawn at once.
- ✅ Change colours, style, font and icon theme; it applies live.

- ✅ (2026-12-19, branch `claude/themes`) Theme choice: the two themes of `ede-data` (light and dark) appear and, when chosen, change the style, the colours, the icon theme and the frame colours; "Apply" saves them; "Defaults" goes back to "Default Light".

- ✅ (2026-12-19, branch `claude/accessibility`) Choose "High Contrast Dark": after "Apply" the interface grows, the title bar is 32 and the cursor 48; the window layout holds.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
