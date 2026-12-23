# ede-applet-bluetooth

Bluetooth in the panel (BlueZ): the icon says whether the radio is on; a click opens a menu with the Bluetooth switch, the paired devices (connect and disconnect, battery) and the devices dialog. Hidden without BlueZ or without an adapter.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-bluetooth-core (find_package(ede-bluetooth-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- at run time: ede-bluetooth-conf, BlueZ

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Left click, Enter or Space: the menu. Other buttons: the dialog.
- The menu lists up to 12 paired devices; pairing is done in `ede-bluetooth-conf`.

## Tests in the VM

- ⬜ (needs an adapter) radio off and on from the menu; connect and disconnect a headset; battery in the tooltip.
- ⬜ BlueZ stopped and started: the applet goes and comes back.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
