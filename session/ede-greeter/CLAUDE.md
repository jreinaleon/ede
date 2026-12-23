# ede-greeter

Graphical login: greetd does PAM and starts the sessions; this component is the screen and its settings.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- nlohmann-json (Debian `nlohmann-json3-dev`, build only)
- At run time: greetd, ede-compositor, `pkexec` (a package of its own in Debian) and a polkit agent such as `mate-polkit` (only to save the settings)

## Programs

- `ede-greeter-session`: what greetd runs as `_greetd`: `ede-compositor -- ede-greeter`, **without applier**, so the compositor has only its safeguard keys and nothing can be launched from the login screen. It clears the console and sends its output to the journal (`journalctl -t ede-greeter`): anything printed there is seen around the login.
- `ede-greeter`: full-screen layer surface; user list (with "Other..."), password, session, keyboard layout (the system one first, then every xkeyboard-config layout unless `keyboard_layouts` narrows them); suspend, restart, shut down (`systemctl`). Speaks greetd-ipc; after `start_session` it sends `exit` to the compositor. The last user and each user's session are in `/var/lib/greetd/ede-greeter.state`.
- `ede-login-conf`: settings (start-up, default session, autologin, appearance, users). Writes nothing itself.
- `ede-login-admin apply`: the only root code (through `pkexec`): validates `key=value` lines from stdin, writes `<greeter prefix>/etc/ede/greeter.db` and `/etc/greetd/config.toml` (first original kept as `config.toml.orig`, VT 7), copies a background picture `_greetd` could not read to `share/wallpapers` of the greeter prefix and enables or disables `greetd.service`. It never restarts greetd: that would end the running session.

The settings are an SQLite database of their own (`edelib::Db`, no package database): greeter and helper run with no user database. See `ede/docs/databases.md`.

## Install

A build that `_greetd` cannot read (a private home) takes `-DEDE_GREETER_BINDIR=/opt/ede/bin`, so that the settings tool calls the system helper and greetd keeps running the system greeter.

It must live where `_greetd` can read it (`/opt/ede`, not a 0700 home), with patched FLTK, ede-core and ede-compositor in the same prefix. Sessions come from `/usr/local/share/wayland-sessions`, `/usr/share/wayland-sessions` and the prefix.

## Pending

- Real screen: log in, wrong password, log out and back, the three power buttons, save from ede-login-conf.

## Accessibility (2026-12-23; headless only)

- Every control is reached with Tab and shows a focus ring; fields and lists have names for screen readers and messages are announced.
- "Accessibility" menu (top right): screen reader (Super+Alt+S), zoom in, out and normal (Super+= / Super+- / Super+0), sticky keys. The keys work from a text field too. The compositor has no bindings here, so the greeter sends the settings itself.
- The screen reader needs `orca` and speech for the `_greetd` user; `ede-greeter-session` makes a session bus if there is none. Not tried with greetd or with sound.
