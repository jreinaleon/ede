# ede-calc

Scientific calculator. FLTK only, no edelib: the binary works on any Wayland desktop.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (CMake rules: find_package(ede-core)); optional, ede-calc also builds with only FLTK

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- It is built with KIND fltk-bare. Without ede-core installed it falls back to plain CMake against FLTK 1.4 (no manual, third digit of the version 0); CI has a job for that.

## Pending

- No SPDX headers yet, on purpose: ede-calc is based on flCalc by Yves Usson (2000, see `README`) and no source file states a licence. A SourceForge project called flcalc says GPL 2, but it is not confirmed that it is the same program. Confirm it, then add the headers and `REUSE.toml`.

- Show "Error" instead of inf/-nan (1/0, log 0, root of a negative).

## Tests in the VM

- ⬜ Calculator (1/0 → "Error").

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Rounded corners (2026-12-25)

With ede-core it links edelib_gui and follows the rounded corners settings (`theme.rounded*`), read at start.
