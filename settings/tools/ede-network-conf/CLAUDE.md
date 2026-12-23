# ede-network-conf

Network connections (NetworkManager): Wi-Fi networks, saved wired, Wi-Fi and VPN connections (connect, edit, delete, import a VPN file) and the state of the devices. `--connect NAME` connects to a Wi-Fi network.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-network-core (find_package(ede-network-core))
- at run time: NetworkManager; `nmcli` to import VPN files (`network-manager-openvpn` for `.ovpn`)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Passwords are saved by NetworkManager in the connection (no secret agent).
- A new network that fails to connect loses its profile and the password is asked again.
- Editing: name, automatic connection, IPv4 (automatic or one manual address), DNS, Wi-Fi password.

## Pending

- 802.1X (enterprise) and WEP networks cannot be set up here (use `nmtui`).
- No IPv6 editing, no creation of wired or VPN connections by hand.
- A VPN that asks for a password each time needs a secret agent, which EDE has not.

## Tests in the VM

- ⬜ Edit the wired connection (manual address and back), as the session user (polkit).
- ⬜ Import a WireGuard or OpenVPN file and connect.
- ⬜ (needs a Wi-Fi card) password, wrong password, hidden network, forget.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
