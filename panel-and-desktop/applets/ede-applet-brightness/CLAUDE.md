# ede-applet-brightness

Screen brightness of the backlight (laptops) with brightnessctl: level in the tooltip, wheel ±5 %, click for a pop-up slider. Never below the lowest visible level.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

- With the panel at the top the popup opens below it (`applet_popup_y()` of the panel SDK, 2026-12-31).

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- at run time `brightnessctl` (writes through logind)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- `edelib/Backlight.h` (shared with ede-screensaver-conf) runs `brightnessctl --class=backlight`; the first backlight device is used.
- Hidden if there is no brightnessctl or no backlight device (desktops, virtual machines).
- The level is read again every 2 s, so changes made with the brightness keys (bindings of the compositor) show up.

## How to test

- Fake `brightnessctl` in the `PATH` of the panel that keeps its level in a file and answers `-m info` with `dev,backlight,50,50%,100`.

## Tests in the VM

- ⬜ A VM has no backlight: it hides without errors. The rest needs a laptop.

## Keyboard and screen readers

- Takes the keyboard focus; Enter or Space open the popup, + and - change the level.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
