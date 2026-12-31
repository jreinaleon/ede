# ede-shortcuts-conf

Keyboard shortcuts of the EDE compositor (what the keybinds of rc.xml and labwc-tweaks were under labwc).

Component of EDE Desktop 3.0 (Wayland, own compositor `ede-compositor`, patched FLTK 1.4, C++23).
Common rules (guidelines, repository list, test order) are in the repo `jreinaleon/ede`, folder `docs/`.
Everything that goes to GitHub is in English (documents, code, comments, commits).

## Depends on

- ede-core (edelib, `Db.h`, `CompositorSession.h`, `single_instance()`)
- At run time: the EDE compositor (`bind` / `unbind` through its IPC socket).

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- A list of the bindings in force (package defaults and the user's changes, `Db::bindings()`), a form (keys, action, argument) and the buttons Add or change and Remove.
- Each change goes to the running compositor first (`compositor_binding_set`), which refuses a combo or an action it does not understand (then nothing is saved), and then to the user's database. Removing a package binding hides it. There is no "restore the default" yet.
- The keys are written as text (`Ctrl+Alt+T`, `Super+L`, `Alt+Button1`): pressing them is not possible, the compositor would run the binding that already exists.
- The Ctrl+Alt+Shift+Fn and Ctrl+Alt+Shift+Backspace safeguards are not bindings and do not show here.
- Without the EDE compositor it says so and exits.

## Tests on the real screen

- ⬜ Add `Super+T` running `foot`, press it; change it; remove it.
- ⬜ Remove a default (e.g. Alt+F9) and see that it stops working at once and stays removed after a restart.

## Rules

- Comments and commit messages in English. Wayland only. Platform: Debian sid.
- Update this file in the same commit when the state or the pending list changes.

The window has a fixed size (2026-12-31), so that `ede-compositor` opens it in the middle of the screen.
