# ede-network-core

NetworkManager over D-Bus for `ede-applet-network` and `ede-network-conf`: a static library, `ede::nmclient`.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- sdbus-c++ 2.0 or newer, through `ede::edelib_dbus`

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- `read()` takes the whole state with one `GetManagedObjects` plus `GetSettings` per saved connection; actions are asynchronous. No text of its own for the user: errors are NetworkManager's (English).
- `update()` reads the secrets first (`GetSecrets`), because `Update()` replaces the profile and would forget the Wi-Fi password or the VPN key.
- IPv4 keys are rewritten only when the IPv4 part changed, so methods the dialog does not offer survive.
- SSIDs are bytes: `printable()` before showing them or using them as a name.
- veth devices count as wired (containers and virtual machines).

## How to test

- `ctest` (text, validation, settings; no NetworkManager needed).
- A real NetworkManager without touching the machine's network: `unshare -n -m` as root, tmpfs on `/run`, `/etc/NetworkManager` and `/var/lib/NetworkManager`, `/sys` mounted read-only (otherwise every device stays unmanaged without udev), `auth-polkit=false`, a veth pair and a private `dbus-daemon` named in `DBUS_SYSTEM_BUS_ADDRESS`.
- Wi-Fi without a card: `python3 -m dbusmock --system --template networkmanager` on a private bus, then `AddWiFiDevice` and `AddAccessPoint`. Its SAE networks fail to connect (a limit of the mock).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
