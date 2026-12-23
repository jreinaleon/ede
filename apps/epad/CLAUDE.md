# epad

The plain text editor of EDE: one window, one file, plain text. Built on `ede-editor-core`: the window is its `PadWindow`, also used by `ede-writer`. Named like the editor of EDE 1, whose code Jose will show later as the model for its look: the present window is the minimal one.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- ede-editor-core (find_package(ede-editor-core))

## Build

`tools/build.sh epad` from the root of `ede`.

## Specification

- `epad [FILE]`: a file that does not exist yet is a new document with that name. `--help`, `--version`.
- File (new, open, save, save as, quit), Edit (undo, redo, clipboard), Search (find, replace, go to line), View (word wrap, line numbers). A toolbar with new, open, save, undo, redo, cut, copy, paste and find.
- Unsaved changes are asked about on new, open, drop and close. Saving over a file changed by another program asks first. The encoding (UTF-8 or Windows-1252) and the line endings of the file are kept.
- Escape closes the find bar, never the window.
- No syntax highlighting, tabs or settings. Colours are the system ones; the font is FLTK's monospace.
- app_id `epad`, desktop file `epad.desktop` ("Text Editor", Accessories), icon `accessories-text-editor`.

## Pending

- The look, after the EDE 1 code.
- Word wrap, line numbers and the window size are not remembered (when they are, in EDE's `Db` with a way to set them from a tool).
- No manual in EDE's help.

## Tests in the VM

- ⬜ Starts from the menu (Accessories) and from a terminal with a file; keys as in the menu.
- ⬜ Open, edit, save, save as; closing with changes asks; Escape does not close the window.
- ⬜ Find, replace and go to line; a file dropped on the window opens.
- ⬜ Spanish texts in the menus, the find bar and the dialogs.

## Rules

- "Less is more": it edits plain text and nothing else.
- Code comments and commit messages in English. Wayland only.
