# ede-screen-lock

Screen lock (swaylock/gtklock/waylock, with `ext-session-lock`; Super+L shortcut of the compositor) and idle (ede-idle: swayidle + swaylock + `ede-output-power`). `ede-output-power --off|--on [OUTPUT]|--list` (C, `wlr-output-power-management`) replaces wlopm.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## ede-swaylock

swaylock has no translations: `swaylock/` fetches swaylock 1.8.6 (pinned commit, MIT), applies `translate.patch` and builds it as `ede-swaylock` (words in `locale/swaylock/`, the layout name from the `xkeyboard-config` catalogue). `ede-screen-lock` prefers it when `/etc/pam.d/swaylock` exists (the `swaylock` package). Without libpam0g-dev and the rest it is not built and the lock stays in English. A new swaylock release is taken by hand: new commit id and check the patch.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))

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
