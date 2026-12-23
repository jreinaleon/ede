# ede-updates

Software updates and installation (catalogue no. 20): `ede-updates`, its background check
`ede-updates --watch` (started by `ede-session-autostart`) and the panel applet `updates.so`
(folder `applet/`), all front ends to PackageKit on the system bus (`core/PackageKit.*`).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules), with sdbus-c++
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- At run time: PackageKit (package `packagekit`), polkit and an agent (`ede-polkit-agent`) for
  the password; a notification server (`ede-notify-daemon`). Without PackageKit the window says
  so, the applet takes no room and the check tries again later.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Window, tab "Updates": what `GetUpdates` says, security ones first and marked, all chosen;
  held back packages are shown and not chosen. "Check now" refreshes the lists.
- Tab "Software": search by name (newest version, native architecture), install, remove.
- Every change is simulated first. If it does more than what was chosen, and always before a
  removal, the list of what will happen is shown and asked about. Removing also removes what
  depends on the package (`allow_deps`); unused dependencies are kept (no `autoremove`).
- Installing and updating ask for signed packages only (`only-trusted`).
- `--watch`: one per session (bus name `org.equinoxproject.Updates`). Two minutes after the
  start, then every `updates.check_hours` hours (default 24, in `ede-core/data/defaults.sql`;
  0 or less: never), it refreshes the lists (skipped while offline) and notifies when there is
  an update it has not told about. It never installs.
- Applet: icon only while there are updates; a click opens the window. It only reads.

## Pending

- No offline update (install at the next restart) and no automatic installation.
- Licence agreements, new repository keys and media changes are shown as a failure.
- Questions of package scripts (debconf) are not asked: the default answer is used.
- No details of an update (changelog) and no search in descriptions.
- `updates.check_hours` has no setting window.

## How to test

- `ctest --test-dir build`: `tests/test.py` is a fake PackageKit and notification server on a
  private bus (needs `python3-dbus` and `python3-gi`; skipped without them).
- The window and the applet: by eye, in a headless compositor, with a real `packagekitd`.

## Tests in the VM

- None yet (`docs/pending-tests.md` 6.25).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
