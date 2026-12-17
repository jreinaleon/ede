# ede-applet-keyboard-layout

Keyboard layout of the session with a flag (kbflags icons): the one in the database (`keyboard.layout`) or, if none is set, the system keyboard (`/etc/default/keyboard`).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core 3.0))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk 3.0))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Pending

- Change the layout from the applet.

## Tests in the VM

- ⬜ (8.1.7) The flag is the system one (Spanish) with nothing chosen, and it changes when the layout is changed with ede-keyboard-conf.
- ✅ Flag.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
