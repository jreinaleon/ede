# ede-applet-clipboard

Clipboard history: while the applet is in the panel everything copied (text and pictures) is kept; a click shows the last entries and picking one puts it back in the clipboard.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- at run time `wl-clipboard` (`wl-paste`, `wl-copy`) and `cliphist`, and a compositor with data-control

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build && cmake --install build
```

## Specification

- The applet starts `wl-paste --type text --watch cliphist store` and the same for `image`; they die with the panel. With the applet out of `panel.applets` nothing is recorded.
- The history is cliphist's (`~/.cache/cliphist/db`, its defaults: 750 entries, kept between sessions). Programs that mark a text as sensitive (password managers) are not recorded (cliphist 0.5 and wl-clipboard 2.3, the versions of Debian sid).
- Menu: the 15 newest entries, "Clear history" (`cliphist wipe`; the clipboard itself stays). The menu opens above the applet, or below it with the panel on top.
- Hidden if one of the three programs is missing or the watchers end at once (no data-control).
- `History.cpp` has everything without widgets (list, labels, running programs with a time limit, no shell).

## How to test

- `ctest`: `history`.
- Headless `ede-compositor` with the panel: copy with `wl-copy`, open the menu, pick, check with `wl-paste`.

## Keyboard and screen readers

- Takes the keyboard focus; Enter or Space open the menu.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
