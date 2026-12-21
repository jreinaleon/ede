# ede-polkit-agent

The authentication agent of the EDE session: polkit asks it for an administrator's password
(saving the login screen settings, time and date…). No menu entry (`NoDisplay=true`): it is
started by `ede-session-autostart` and only shows its dialog when polkit asks.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- libpolkit-agent-1 (Debian `libpolkit-agent-1-dev`), which brings GLib. The password is checked by
  its helper, never by this program.

## Notes

- GLib's loop is the main one; `Fl::check()` runs from a timeout (20 ms with the dialog, 500 ms without).
- One request at a time; three tries; closing or Escape dismisses it (`pkexec` exits with 126).

## Pending

- Real screen: the right password (only the wrong one and dismissal were tried, headless, 2026-12-21).
- Own repository on GitHub.
