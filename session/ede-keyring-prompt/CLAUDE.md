# ede-keyring-prompt

The dialog for the password of a keyring (create, unlock, change), in FLTK, in place of GNOME's
`gcr-prompter` (2026-12-31). It owns `org.gnome.keyring.SystemPrompter` on the session bus, which
gnome-keyring and `pinentry-gnome3` ask. No menu entry (`NoDisplay=true`): it is started by
`ede-session-autostart` and only shows its dialog when asked.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- libgcr-4 (Debian `libgcr-4-dev`), which brings GLib. It implements the D-Bus protocol and
  encrypts the password; this program only implements the `GcrPrompt` interface.

## Notes

- No D-Bus service file: it would clash with the one of GNOME's package. If the program is not
  running, D-Bus starts GNOME's prompter, so a password can still be typed.
- The texts of the dialog (title, message, buttons "Unlock"…) come from the client, translated by
  it; only "Password:", "Confirm:" and the fallbacks are ours.
- GLib's loop is the main one; `Fl::check()` runs from a timeout.
- The client's window id is ignored: the dialog is not attached to the program that asked.

## Tests

- Cloud (2026-12-31, Ubuntu 26.10, headless compositor, real gnome-keyring 51): new keyring,
  passwords that do not match, unlock, wrong password, cancel and the confirmation for an empty
  password, in Spanish. Not tried: the "unlock automatically" check box and `pinentry-gnome3`.
  Real screen: `docs/pending-tests.md`, 6.57.
