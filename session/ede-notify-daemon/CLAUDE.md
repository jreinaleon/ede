# ede-notify-daemon

Notification server org.freedesktop.Notifications; the notifications are layer-shell layers.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- sdbus-c++ ≥ 2.0 (Debian sid package), through `ede::edelib_dbus`; D-Bus is driven from the FLTK loop with `edelib::SdbusFltk` (no thread)
- ede-fltk

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Notify returns the id, replaces_id, CloseNotification, NotificationClosed signal with reason 1/2/3; capabilities body and icon-static.
- Critical ones do not expire; expire_timeout=0 means "never".

## Pending

- Reposition the others when one is closed.
- Actions (ActionInvoked), images in hints, time by urgency.

## How to test

- notify-send, gdbus call, dbus-monitor.

## Tests in the VM

- ✅ Normal ones expire, critical ones stay.
- ⬜ Several at once without overlapping; actions.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
