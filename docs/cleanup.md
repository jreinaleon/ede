# Cleanup to go over later

Noted while working on other things, to be reviewed across the whole project (Jose,
2026-12-21). Add here what is seen and not done; remove it when done.

## Configuration still in text files (the rule is SQLite, see `databases.md`)

| File (`~/.config/ede/`) | Used by |
|---|---|
| `ede-launch.conf` (also installed in `etc/xdg/ede`) | `ede-launch`, `ede-preferred-applications`, `ede-ide` |
| `ede-idle.conf` | `ede-idle`, `ede-screensaver-conf` |
| `ede-keyboard.conf` | `ede-keyboard-conf`, `ede-applet-keyboard-layout` |
| `ede-settings.conf` | every `edelib::Window` (theme and font) |
| `ede/ede-files.conf` (the `ede` folder is repeated) | `ede-files` |
| `ede-ide.conf` | `ede-ide` |

## Translations

- Every component has a Spanish `es.po` (2026-12-21), terminal messages included. ⬜ The wording is to be checked by Jose on the real screen.
- Not translated: the messages of `ede-compositor` (about 80 log calls; `wlr_log` pastes its format to a literal, so it needs a helper macro and a build with wlroots 0.20); `ede-tip-compiler` (a build tool); debug traces; the body of the bug report sent to GitHub; D-Bus error strings.
- The buttons of FLTK's own dialogs (file chooser: "Cancel", "Show hidden files", "Favorites") are in English.

## Dialogs and widgets

- A popup menu taller than the screen ends a program whose window is a layer surface
  (`xdg_popup has no parent`, FLTK): seen in the login screen, worked around there with a list
  inside the window. The panel uses popups too.
- `ede-ide` uses `Fl_Native_File_Chooser` and the other tools `Fl_File_Chooser`: both show the
  FLTK dialog now; one way of asking for a file would do.

## Parts that are not EDE's

- `mate-polkit` (GTK) is still installed on `ede-sid`; `ede-polkit-agent` replaces it, it can be removed once tried.
- The reason shown by the polkit dialog is the generic one of `pkexec`: a `.policy` file of EDE would give its own text.

## Documents

- `01-repositories.md` still says there is one repository per component; `ede` is now the only one.
- `~/ede-work-v2/build/ede-core` still points to a removed worktree (`wt-tz`); ede-core was built in `build/ede-core-tree` instead (2026-12-21).
