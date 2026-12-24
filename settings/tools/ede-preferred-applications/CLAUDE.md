# ede-preferred-applications

Preferred applications: browser, terminal, file manager.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-launch

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Default external browser Firefox ESR (in Debian the binary is firefox-esr) or x-www-browser.
- File manager: EDE Files (`ede-files`) first in the list and the default of `preferred.file_manager` (2026-12-20); `ede-launch` falls back to it when the chosen one is not installed.

## Pending

- Update the lists (Midori and Seamonkey are outdated) and show only what is installed.

## Tests in the VM

- ⬜ Choose browser, terminal and files; that they are used.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
