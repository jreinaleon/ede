# ede-applet-clock

Clock; a click opens ede-timedate.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- ede-timedate

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- 12 or 24 hours from the database key `clock.format` (set by ede-timedate), else from the locale (`edelib/ClockFormat.h`); the foreign callback `ede-clock-format` makes it read the key again. The width fits the longest time of the format and the panel lays the applets out again when it changes.
- Tooltip: the full date in the user's language (`LC_TIME`, set by `EDE_APPLICATION`).

## Tests in the VM

- ✅ Clock and shading on mouse over.
- ✅ Headless, `ede-sid` (2026-12-20): es_ES shows 14:14:32; after saving `12` it changed at once to "02:14:35 p. m." with a wider box, and back with `24`.
- ✅ Real screen: change the format in ede-timedate and see the panel follow.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Takes the keyboard focus; Enter or Space open ede-timedate.
