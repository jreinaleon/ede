# ede-passwords

Saved passwords and keyrings (catalogue no. 29). New (2026-12-23). It is a front end of the
Secret Service (`org.freedesktop.secrets`) through libsecret; gnome-keyring is the service EDE
recommends. It keeps nothing itself.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- libsecret-1 0.20 or later
- at run time: gnome-keyring (or another Secret Service: without one the window says so);
  `wl-copy` to copy passwords (2.3 or later to keep them out of the clipboard history)

## Build

`tools/build.sh ede-passwords` from the root of `ede`; tests with `--tests`.

## Specification

- `core/store.{h,cpp}`: keyrings and passwords, all asynchronous; no window, no user texts.
  `core/clip.{h,cpp}`: the clipboard. `ede-passwords.cpp`, `dialogs.cpp`: the window.
- Passwords: list by keyring or all together, search by name and attributes, show, copy
  password or user name, add (with a generator), change, delete. Keyrings: lock, unlock,
  create, delete, make default, change its password.
- Passwords of the keyrings themselves are only asked by the service, never by this program.
- Safeguards:
  - A password is read from the service only to show or copy it; it leaves the window and the
    clipboard after 45 seconds, on lock and on exit.
  - It is copied with `wl-copy --sensitive`, never through FLTK's clipboard.
  - Only items made here (schema `org.equinoxproject.ede.Password`) have their user and
    address edited: other programs find theirs by those attributes.

## Traps

- The service's password window is a program started by D-Bus: it needs `WAYLAND_DISPLAY` in
  the activation environment (`ede-session-autostart` sets it).
- Change of a keyring's password is gnome-keyring's private interface
  (`InternalUnsupportedGuiltRiddenInterface`), which Seahorse uses too.
- The LeakSanitizer reports small leaks inside libsecret: run with `ASAN_OPTIONS=detect_leaks=0`.

## Pending

- No import or export, no certificates or SSH keys, no move between keyrings, no editing of
  other attributes.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## How to test

- `ctest`: `store`, against a gnome-keyring of its own (`tests/run-with-keyring.sh`: private
  bus and home); skipped without gnome-keyring.
- Done in the cloud (Ubuntu 24.04, gnome-keyring 46, headless sway): the test, also with
  ASan/UBSan, and the window with the real service and its password windows.

## Tests in the VM

- ⬜ Test 6.35 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
