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
- `ede-compositor` stays in English (Jose's decision, 2026-12-21).
- Not translated: `ede-tip-compiler` (a build tool); debug traces; the body of the bug report sent to GitHub; D-Bus error strings.
- The buttons of FLTK's own dialogs (file chooser: "Cancel", "Show hidden files", "Favorites") are in English.

## Dialogs and widgets

- A popup menu taller than the screen ends a program whose window is a layer surface
  (`xdg_popup has no parent`, FLTK): seen in the login screen, worked around there with a list
  inside the window. The panel uses popups too.
- `ede-ide` uses `Fl_Native_File_Chooser` and the other tools `Fl_File_Chooser`: both show the
  FLTK dialog now; one way of asking for a file would do.

## Code

- FLTK 1.4.3 crashes (`wl_keyboard_modifiers`, `seat->xkb_state` null) if the compositor sends modifiers before a keymap; seen in headless sway after a `wtype` virtual keyboard went away (2026-12-23). A null check in a patch of `base/ede-fltk` would cover it.
- FLTK (1.4.3) crashes in `wl_keyboard_modifiers` (NULL xkb state) when the modifiers arrive before a keymap: seen once in headless sway with two virtual keyboards (`wtype` and `vinput`), in `epad` (2026-12-22). Not seen with a real keyboard.
- The find bar of `ede-ide` and `epad` cannot reach the Replace field with Tab (only with the mouse); it was so before the split (2026-12-22).
- `EDE_CONSOLE_APPLICATION` (`edelib/Ede.h`) cannot be used: its macro has an unbalanced parenthesis. No program uses it (seen on 2026-12-22).

## Parts that are not EDE's

- `mate-polkit` (GTK) is still installed on `ede-sid`; `ede-polkit-agent` replaces it, it can be removed once tried.
- The reason shown by the polkit dialog is the generic one of `pkexec`: a `.policy` file of EDE would give its own text.

## Documents

- The CI of `ede` fails since before 2026-12-22 on `tools/check/english.sh`: `ede-pruebas-pendientes.md` (Jose's Spanish copy, at the root of the repository) and two quoted Spanish lines in `accessibility.md`.
- `01-repositories.md` still says there is one repository per component; `ede` is now the only one.
- `~/ede-work-v2/build/ede-core` still points to a removed worktree (`wt-tz`); ede-core was built in `build/ede-core-tree` instead (2026-12-21).

## Seen while moving to RAII and the standard library (2026-12-23), not changed

- **Data loss risk:** `ede-files` deleting a folder that holds a symbolic link to a folder deletes what is inside the link's target.
- `ede-files`: the mailcap files are read only when none of them exists (misplaced brace in `mailcap.cpp`).
- `ede-files`: Properties shows the size of a directory entry where the file size is meant; sorting by the date column does nothing.
- `edelib`: `DesktopFile::create_new` has no `break` for the `Directory` type; `fork_child_sync` in `Run` tests `WIFEXITED` the wrong way round.
- Raw pointers left on purpose: the windows deleted at the end of `main`, FLTK's copied widgets (`Fl_Icon_Browser.cxx`, `Flu_Wrap_Group.cpp`), `ede-web`'s `engine_wpe.cpp` (not built in the cloud), the password handed to libvncclient.
