# ede-bluetooth-core

BlueZ over D-Bus for `ede-applet-bluetooth` and `ede-bluetooth-conf`: a static library, `ede::bluez`.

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

- `Client::read()` takes the whole state with one `GetManagedObjects`, only if `org.bluez` has an owner (2026-12-25): a call to a BlueZ that is not running asks the bus to start it, which without an adapter never ends and held the panel back until the timeout. EDE does not start BlueZ. Only one adapter is offered: the powered one, else the first. Actions are asynchronous; errors are BlueZ's (English).
- `pair()` pairs, marks the device trusted (so it reconnects without asking) and tries to connect it (a failed connection is not reported).
- `Agent` (capability `KeyboardDisplay`, default agent) turns the calls of BlueZ into `Question`s. It refuses calls that do not come from the owner of `org.bluez`, because anyone on the system bus can call it.
- Names are safeguarded with `printable()`; a PIN has 1 to 16 characters, a passkey 1 to 6 digits.

## How to test

- `ctest`: the text functions, and the client and the agent against `tests/fake_bluez.py` on a private bus (needs `dbus-daemon`, `python3-dbus` and `python3-gi`; skipped without them).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
