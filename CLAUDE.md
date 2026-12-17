# ede-launch

Launcher (Run Program… and EDE launches) and the D-Bus service org.equinoxproject.Launch.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core 3.0))
- ede-bug-tools

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- The child inherits stdin/stdout/stderr; no limit on the arguments; an empty command = "not found".
- Default preferred applications: x-terminal-emulator and x-www-browser.

## Pending

- xdg-activation as a replacement for startup-notification (FLTK 1.5).
- D-Bus name org.equinoxproject.* according to the decision on upstream (left pending by Jose, 2026-12-17).

## Tests in the VM

- ⬜ Run Program…

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
