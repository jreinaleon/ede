# ede-keyboard-conf

Keyboard layout. It saves `keyboard.layout` in the database and sends it to the EDE compositor (`edelib::compositor_setting_set`). Under labwc (a frozen session) it writes XKB_DEFAULT_LAYOUT in ~/.config/labwc/environment and reconfigures labwc.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (`CompositorSession.h`; edelib and CMake rules; `single_instance()`)
- ede-session

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Reads the layouts from evdev.lst (xkb-data).
- **Single instance** (`edelib::single_instance`): each click on the flag of the panel starts the program; if it is already open it does not open another and the compositor brings the open one to the front.

## Tests in the VM

- ⬜ (8.1.7) With the own compositor: changing the layout applies at once and the flag of the panel follows it; with no saved layout the system one (Spanish) shows.
- ✅ Single instance (doc 06, points 1 and 13; VM 2026-12-15): several clicks on the flag open a single dialog, which comes to the front (also when minimised).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

The window has a fixed size (2026-12-31), so that `ede-compositor` opens it in the middle of the screen.
