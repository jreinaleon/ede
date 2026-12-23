# ede-remote

The remote desktop program of EDE: connects to other computers by RDP or VNC (catalogue no. 38).
New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- libvncclient (package `libvncserver-dev`); its test also uses libvncserver
- at run time, for RDP: a FreeRDP 3 client, `sdl-freerdp3` (package `freerdp3-sdl`), else
  `wlfreerdp3`. Never the X11 one. Without it the window says what is missing.

## Build

`tools/build.sh ede-remote` from the root of `ede`; tests with `--tests`.

## Specification

- A list of saved connections and a form: name, protocol, address, user, domain, full screen,
  clipboard, sound, home folder (RDP), only watch (VNC). Kept in
  `$XDG_CONFIG_HOME/ede/remote-connections`, mode 0600. Passwords are never saved: they are
  asked for at each connection.
- Address: `host`, `host:port`, `[v6]:port`; for VNC `host:N` with N below 100 is display N and
  `host::N` a port. `ede-remote vnc://...` or `rdp://...` fills the form and connects nothing.
- Each session is a process of its own; closing the main window leaves them open.
- RDP: FreeRDP gets its arguments, password included, from a file in memory
  (`/args-from:fd:N`), never on the command line. `/cert:tofu`: the certificate is kept the
  first time and a different one is refused; any question asked on a terminal is answered "no"
  (without it a changed certificate left the client waiting for ever). The SDL client is run
  with the Wayland video driver.
- VNC: our own window (`ede-remote --vnc-view`, the connection on its standard input) over
  libvncclient: password or user and password, fit to window, full screen (F8), Ctrl+Alt+Del,
  clipboard as Latin-1, remote size changes. Time limits: 15 s to connect, 30 s for a message.
- What needs no window is in `core/` (`connection.{h,cpp}`, `vnc.{h,cpp}`), tested by
  `tests/test_remote.cpp` and `tests/test_vnc.cpp` (against a libvncserver server).

## Limits and pending

- Plain VNC is not encrypted: use it on a trusted network or through a VPN or SSH tunnel (no
  tunnel is made by the program). A certificate is checked only for VeNCrypt X.509, against the
  system's authorities.
- A VNC window does not answer while it connects or while a server stalls in the middle of a
  message (up to the time limits).
- Keys that the local compositor takes (Super shortcuts) do not reach the other computer.
- No file transfer for VNC, no saved passwords, no remote audio for VNC, no discovery of
  computers, no choice of RDP colour depth or size.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ With a Windows computer or xrdp, using `sdl-freerdp3`: window and full screen, keyboard,
  clipboard both ways, sound, the home folder, a wrong password.
- ⬜ With a VNC server (wayvnc, TigerVNC): keyboard with a Spanish layout (AltGr, dead keys),
  pointer, wheel, clipboard both ways, F8, a server that goes away.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
