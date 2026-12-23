# ede-bluetooth-conf

Bluetooth devices (BlueZ): radio on and off, visibility, search, pairing (passkey, PIN, permission), connect, disconnect and forget, with the battery level.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-bluetooth-core (find_package(ede-bluetooth-core))
- at run time: BlueZ; for headsets, the Bluetooth module of the sound server (`libspa-0.2-bluetooth` or `pulseaudio-module-bluetooth`)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- While the window is open the program is the default pairing agent. Its question window is not modal and never blocks, because BlueZ may withdraw the question.
- The search runs while "Search for devices" is ticked (on by default); BlueZ stops it when the program ends. Unpaired devices without a name are not listed.
- Visibility to other devices ends by the timeout of BlueZ (3 minutes by default).

## Pending

- Nothing answers a device that starts a pairing while the dialog is closed.
- No file transfer (OBEX), no choice among several adapters, no `bluetoothctl` fallback.
- A radio blocked with rfkill shows BlueZ's own error when it is switched on.

## Tests in the VM

- ⬜ (needs an adapter) pair a phone (confirm the passkey), a keyboard (type it) and a headset; connect, disconnect, forget.
- ⬜ Pair from the phone's side with "Visible to other devices".

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
