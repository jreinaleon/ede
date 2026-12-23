# ede-accessibility-conf

Accessibility settings of EDE (screen reader, keyboard and pointer help, magnifier).

Component of EDE Desktop 3.0 (Wayland, own compositor `ede-compositor`, patched FLTK 1.4, C++23).
Common rules (guidelines, repository list, test order) are in the repo `jreinaleon/ede`, folder `docs/`.
Everything that goes to GitHub is in English (documents, code, comments, commits).

## Depends on

- ede-core (edelib: `Db`, `CompositorSession.h`, `single_instance()`)
- At run time: the EDE compositor (`keyboard.*` accessibility settings, `magnifier.step`), ede-appearance (the button for contrast, text and cursor size), Orca, `busctl`. Each is optional: what is missing is greyed out or says so.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Tabs: Seeing (screen reader on/off, "Screen reader options..." opens `orca --setup`, magnifier step, button to ede-appearance), Keyboard (sticky, slow, bounce keys, Caps/Num Lock notice, focus frame) and Pointer (mouse keys and speed).
- Compositor settings go to the database and to the running compositor at once (`edelib::compositor_setting_set`). Without the EDE compositor they are greyed out; the screen reader still works.
- The screen reader is saved as `accessibility.screen_reader`. `--screen-reader on|off|toggle` is what the Super+Alt+S binding runs; `--screen-reader session` is run by `ede-session-autostart` at login.
- The focus frame is FLTK's own option (`Fl::OPTION_VISIBLE_FOCUS`); programs read it when they start.
- Single instance (the `--screen-reader` commands are not).

## Tests on the real screen

- ⬜ All of it (`ede/docs/pending-tests.md`, section 9).

## Rules

- Comments and commit messages in English. Wayland only. Platform: Debian sid.
- Update this file in the same commit when the state or the pending list changes.
