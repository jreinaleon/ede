# ede-about

The "About EDE" window.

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

- Rewrite the content: EDE Desktop 3.0, original and new authors, what is new (Wayland, own compositor, FLTK 1.4) and links.
- References to equinox-project.org: still to decide whether EDE 3 is proposed to the original authors or the project's own links are used (left pending by Jose, 2026-12-17).

## Tests in the VM

- ⬜ About EDE (content still to be rewritten).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
