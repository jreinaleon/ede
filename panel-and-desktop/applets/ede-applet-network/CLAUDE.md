# ede-applet-network

Network state in the panel (NetworkManager): the icon shows the connection in use; a click opens a menu with the Wi-Fi switch, the networks in range, wired and VPN connections and the connections dialog. Hidden without NetworkManager.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-network-core (find_package(ede-network-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- at run time: ede-network-conf, NetworkManager

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

## Specification

- Left click, Enter or Space: the menu. Other buttons: the dialog.
- A network that needs a password, or a saved one that stops connecting, is handed to `ede-network-conf --connect NAME`: the panel asks for no passwords.
- The menu lists the 12 strongest networks; the dialog lists all.

## Pending

- No signal-strength or lock icons in the menu; a network that asks for something ends in "...".

## Tests in the VM

- ⬜ Wired icon and tooltip; disconnect and connect from the menu; NetworkManager stopped and started.
- ⬜ (needs a Wi-Fi card) connect to open, saved and new protected networks; wrong password.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
