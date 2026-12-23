# ede-display-conf

Resolution, position and scale of the screens (number 8 of the application catalogue).

Component of EDE Desktop 3.0 (Wayland, own compositor `ede-compositor`, patched FLTK 1.4, C++23).
Common rules (guidelines, repository list, test order) are in the repo `jreinaleon/ede`, folder `docs/`.
Everything that goes to GitHub is in English (documents, code, comments, commits).

## Depends on

- ede-core (edelib, `CompositorSession.h`, `single_instance()`), wayland-client
- At run time: the EDE compositor (`wlr-output-management` and the `output.NAME.*` settings).

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- A drawing of the screens to scale (drag one: it snaps against another) and, for the chosen one, resolution, refresh rate, scale (100 to 300 %) and position as two numbers (the keyboard way).
- OK and Apply send every screen at once through `wlr-output-management`, then ask to keep it: without an answer in 15 seconds (Enter, Escape and closing also count as no) the previous configuration comes back.
- Only what is kept is saved: `output.NAME.mode` (`WxH@mHz`), `output.NAME.scale` and `output.NAME.position` (`X,Y`), which the applier sends to the compositor at login. The settings are by connector name, so another monitor on the same connector gets them too (the compositor falls back to the preferred mode if it does not have that resolution).
- Screens plugged or unplugged while it is open reload the window.
- Not done: turning a screen off, rotation, mirroring. The compositor refuses a request that turns a screen off.
- Without the EDE compositor it says so and exits. Single instance.
- `protocols/` has the XML of `wlr-output-management` (from wlroots, its own notice).

## Tests

Headless (two outputs of `ede-compositor --test-protocols`, `vinput`, `grim`; outputs without a list of modes, so only scale and position could be tried there).

## Tests on the real screen

- ⬜ The list of resolutions and refresh rates of the screen; changing one, keeping it, and letting the 15 seconds pass.
- ⬜ Scale 150 %: panel, desktop and windows follow.
- ⬜ The kept configuration is back after logging in again.
- ⬜ Two screens (VirtualBox can offer a second one): dragging, and unplugging one.

## Rules

- Comments and commit messages in English. Wayland only. Platform: Debian sid.
- Update this file in the same commit when the state or the pending list changes.
