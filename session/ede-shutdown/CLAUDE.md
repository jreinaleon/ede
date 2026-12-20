# ede-shutdown

Exit dialog: log out (it sends `exit` to the compositor through its IPC; SIGTERM to LABWC_PID under the frozen labwc session), shut down and restart through logind.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- sdbus-c++ ≥ 2.0 (Debian sid package), through `ede::edelib_dbus`; D-Bus is driven from the FLTK loop with `edelib::SdbusFltk` (no thread)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- CanPowerOff/CanReboot → PowerOff/Reboot(true); without logind, ask whether to use shutdown.
- Everything privileged goes through polkit.

## Pending

- Suspend and hibernate (CanSuspend/Suspend).

## How to test

- Private system bus with a simulated logind.

## Tests in the VM

- ⬜ (8.1.7) Log out on the own compositor ends the session (`exit` through the IPC); shut down and restart still work with polkitd.
- ✅ Log out, shut down and restart.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
