# ede-input-conf

Mouse, touchpad and cursor of the EDE compositor (what labwc-tweaks did under labwc).

Component of EDE Desktop 3.0 (Wayland, own compositor `ede-compositor`, patched FLTK 1.4, C++23).
Common rules (guidelines, repository list, test order) are in the repo `jreinaleon/ede`, folder `docs/`.
Everything that goes to GitHub is in English (documents, code, comments, commits).

## Depends on

- ede-core (edelib, `CompositorSession.h`, `single_instance()`)
- At run time: the EDE compositor (`pointer.*`, `touchpad.*`, `cursor.*` settings, 8.1.7).

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Three tabs: Mouse and Touchpad (natural scrolling, left-handed, constant speed = flat profile, pointer speed -1..1; touchpad also tap to click and disable while typing) and Cursor (theme from the icon directories that have `cursors/`, showing the one in use by its name, with no "Default" entry; size 8..128). The system theme is saved as "" (it follows the system).
- OK and Apply save each setting in the user's database and send it to the running compositor (`edelib::compositor_setting_set`), so it applies at once to the devices that exist and the ones plugged later. A theme or size reaches programs started afterwards (`XCURSOR_THEME`, `XCURSOR_SIZE` of the compositor's environment).
- Without the EDE compositor it says so and exits (under labwc, use labwc-tweaks).
- Single instance.

## Tests on the real screen

- ✅ Natural scrolling and speed on the mouse of the VM (Jose, 2026-12-21). The speed only shows with VirtualBox mouse integration off (an absolute pointer has no speed). No touchpad in the VM: still to try on real hardware.
- ✅ Cursor theme Adwaita and size 48: new programs use them (Jose, 2026-12-21). Adwaita is also the system default and the only theme installed on the VM, so a change of theme is not visible there.
- ⬜ Left-handed: the two buttons swap at once, and swap back when unticked.

## Rules

- Comments and commit messages in English. Wayland only. Platform: Debian sid.
- Update this file in the same commit when the state or the pending list changes.

- The cursor size is a list of the sizes of the chosen theme (`edelib::cursor_theme_sizes`), since 2026-12-21.
