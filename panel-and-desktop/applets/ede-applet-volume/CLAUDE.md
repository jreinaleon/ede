# ede-applet-volume

Volume with wpctl or pactl: pop-up slider, wheel ±5 %, middle click mutes, right click opens the mixer (ede-mixer, else pavucontrol).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

- With the panel at the top the popup opens below it (`applet_popup_y()` of the panel SDK, 2026-12-31).

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- The pop-up is an FLTK tooltip with POPUP and a background widget that receives the mouse (otherwise FLTK resizes it as a tooltip and in an xdg_popup that is a protocol error).
- Hidden if there is no sound tool.

## Pending

- Listen for changes instead of polling (pactl subscribe or PipeWire).

## How to test

- Fake wpctl that keeps its state in a file.

## Tests in the VM

- ✅ Slider, wheel, balloon, mute, mixer, shading.
- ✅ Slider position at scale 1.5.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Takes the keyboard focus; Enter or Space open the popup, + and - change the level, M mutes. The popup itself takes no keys.
