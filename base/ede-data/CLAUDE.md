# ede-data

Common data: icon themes edeneu and edeneu-svg, wallpapers, MIME types, themes (the default appearance is the `theme.*` keys of ede-core).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Default wallpaper raindrops-1600x1200.jpg (used by ede-desktop).
- Default icon theme: Papirus (from the system); edeneu as a fallback.
- Themes (`themes/`, 2026-12-19): a folder with a `theme.conf` that sets style, colours, icon theme and window-frame colours in one step; format in `themes/README.md`. Installed in `share/ede/themes/`. Twelve themes: the EDE defaults (light, dark), two high-contrast ones for accessibility (large text, title bar and cursor), and eight from known palettes (Nord, Dracula, Solarized, Gruvbox, Catppuccin); sources and licences in `themes/README.md` (the Gruvbox licence is not confirmed). The wallpaper is not part of a theme. `ede-appearance` lists them (choice "Theme:") and fills its controls; nothing is saved until Apply or OK.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
