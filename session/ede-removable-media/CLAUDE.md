# ede-removable-media

Removable devices (catalogue no. 3): `ede-removable-media`, started by `ede-session-autostart`,
and the panel applet `removable_media.so` (folder `applet/`), both front ends to udisks2 on the
system bus. There is no daemon of our own behind them and no channel between the two: each
reads udisks2.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules), with sdbus-c++
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- At run time: udisks2; a notification server (ede-notify-daemon) and ede-launch (to open the
  folder). Without udisks2 the applet takes no room and the program only waits.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- A volume is shown if its drive is removable (removable drive or media, USB or SD bus) and
  udisks does not mark it as system or ignored (`Udisks.cpp`). Internal disks never are, and the
  program refuses to act on them.
- Without arguments: one copy per session (bus name `org.equinoxproject.RemovableMedia`). What is
  there at the start is left alone. A new volume is mounted if `media.automount` of `Db` is not 0
  (default in `ede-core/data/defaults.sql`) and udisks says `HintAuto`, without asking for a
  password, and a notification says where. An encrypted one is only announced.
- Actions (`--open`, `--mount`, `--unmount`, `--eject`, `--unlock` and the block object): one
  process each, so a slow device never stops the panel; errors are notifications.
- Eject: unmounts every filesystem of the drive, locks its unlocked devices, then `Eject` if the
  drive can and `PowerOff` if it can and is not optical.
- Applet: icon only while there is a volume; its menu has one submenu per volume. The menu is
  placed above a bottom panel and below a top one (`panel.position`).

## Pending

- No warning when a mounted device is pulled out without ejecting.
- No "Open" button in the notification: `ede-notify-daemon` has no actions.
- `media.automount` has no setting window.
- The passphrase is not stored in a keyring.
- Network and phone (MTP) filesystems are not udisks2's and are not here.

## How to test

- `ctest --test-dir build`: `tests/test.py` is a fake udisks2 and notification server on a
  private bus (needs `python3-dbus` and `python3-gi`; skipped without them).
- The applet and the passphrase dialog: by eye, in a headless compositor with the panel.

## Tests in the VM

- None yet (`docs/pending-tests.md` 6.19). Only the fake udisks2 has been used.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
