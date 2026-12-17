# ede-screen-lock

Screen lock (swaylock/gtklock/waylock, with `ext-session-lock`; Super+L shortcut of the compositor) and idle (ede-idle: swayidle + swaylock + `ede-output-power`). `ede-output-power --off|--on [OUTPUT]|--list` (C, `wlr-output-power-management`) replaces wlopm.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core 3.0))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Pending

- Lock before suspending.

## Tests in the VM

- ⬜ Super+L locks with the own compositor; `ede-output-power --off` turns the screen off and `--on` (or moving the mouse with `ede-idle`) turns it on.
- ⬜ Screen Lock and unlocking with a password.
- ⬜ Idle: lock and screen off after the configured time.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
