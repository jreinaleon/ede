# ede-applet-cpu-monitor

CPU usage from /proc/stat (percentages that add up to 100; label = busy).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Pending

- `CpuMonitor.cpp` has no SPDX header on purpose: it comes from IceWM (Marko Macek, 1998-2001; the file does not state the licence) and contains the `percentages()` function of `top` (William LeFebvre; free to redistribute if the comment stays intact). Find out the real licence of both and then add the header (`reuse lint` fails on this file until then).

## How to test

- yes > /dev/null to load the CPU.

## Tests in the VM

- ✅ CPU.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
- Off by default since 2026-12-23: it is switched on in `ede-panel-conf`.
