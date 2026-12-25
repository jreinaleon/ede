# ede-ide

Code editor with build commands, inspired by Glimmer (the GNOME 1 editor by Chris Phelps): tabs, syntax highlighting from Glimmer's `.lang` files, search and replace, compile/debug/run with clickable errors, bookmarks, sessions, scripts, printing. Formerly `ede-glimmer`: Jose's own repository, brought into the tree on 2026-12-20 with its full history (`git subtree add`) and renamed to `ede-ide` (binary, desktop file, icons, manual page, data and configuration paths). The C++ namespace and the internal libraries keep the name `glimmer`, and so do the script interface (`GLIMMER_*` variables, `glimmer-output:`) and the `<glimmer-definition>` format, on purpose: they are Glimmer's.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (CMake rules and edelib: find_package(ede-core)); optional, ede-ide also builds with only FLTK 1.4 (`fltk-config`), without edelib
- ede-term-core (the terminal of the bottom panel; only with ede-core)
- ede-editor-core (document, editor widget, find bar, highlighting and search: find_package(ede-editor-core)); without ede-core it is added from `../../base/ede-editor-core`
- At run time, optional: an external terminal (only if set in Preferences, or in a build without ede-core); `python3` for the bundled scripts; `man` for manual pages in a tab

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work-v2/install`, in the package `/opt/ede`). Or `tools/build.sh ede-ide` from the root of `ede`.

## Specification

- With ede-core: links `ede::fltk` and `ede::edelib` (`edelib::Db` for the preferences and the preferred terminal); `--version` prints `ede-ide <EDE_VERSION>` (third digit from git), the About box only the series. Without ede-core: plain CMake against `fltk-config` (static FLTK), no edelib, third digit 0; CI has a `standalone` job for that.
- Its own `config.h` is called `ede-ide-config.h`, because ede-core puts a `config.h` of its own in the include path.
- `src/core/` is the program's logic without windows (build commands, INI, inserted texts, paths); `src/ui/` the FLTK interface. The document, editor, highlighting and search are in `ede-editor-core`. `tests/test_core.cpp` (headless) covers `src/core/` and the highlighting with the bundled languages.
- Files: preferences and build commands in the keys `ide.*` of the EDE database (`ui/Preferences.cpp`; only what differs from the default), `~/.config/ede/ede-ide/` (recent files, sessions), `~/.local/share/ede-ide/{languages,scripts}/` (the user's own). Installed data in `<prefix>/share/ede-ide/`.
- app_id `ede-ide` (`xclass`), desktop file `ede-ide.desktop`, icon `ede-ide`.
- Command line: the options of the original Glimmer (`-f/--file`, `-l/--line`, `-s/--session`, `-n/--none`; long ones also as `--name=value`), plus `+LINE`, `FILE:LINE:COLUMN`, `--new-session` and FLTK's own. With `-n` the last session and the files given without `-f` are not opened.
- `%term%` commands (run, debug) run in a terminal in the bottom panel (`edeterm::Terminal` of ede-term-core, in the place of the output list), where the program can be typed to; with a terminal set in Preferences they open that one instead. A build without ede-core has no panel terminal and uses an external one.
- Toolbar: icons only, from the icon theme; `data/toolbar/*.svg` (installed in `share/ede-ide/toolbar`) stand in for the ones the theme lacks.
- Document tabs are reordered by dragging them (or Window > Move File).
- FLTK's own file and print dialogs are always used (the GTK ones cannot be placed over a Wayland window; the X11-only option to use them was removed on 2026-12-20).

## Pending

- Settings are the `ide.*` keys of the EDE database (rows in `base/ede-core/data/keys.sql`); `IniFile` is the in-memory form, and the file of a build without edelib. The build commands per language are defaults in the code and in the `.lang` files.
- Build commands and filters run through `/bin/sh` with the file name in them (that is what an IDE does, as Glimmer did); the file name is quoted in the defaults. Review against the rule "no shell with user text".
- Left from the time it also ran on X11: `App::on_wayland()` and the xterm check of `EditorWindowTools.cpp` (harmless with EDE's Wayland-only FLTK).
- No manual in EDE's help (`ede_manual`) yet, only the manual page `data/ede-ide.1`.
- No translations (`ede_translation_strings`) yet.
- A configuration of the old name (`~/.config/ede/ede-glimmer.conf`) is not read.

## Tests in the VM

- ⬜ Starts from the menu (Development) and from a terminal with files (`ede-ide file.c:12`).
- ⬜ Highlighting, search and replace, go to line, bookmarks, tabs (drag to reorder, middle click).
- ⬜ Build menu: F9 compiles a C file, a click on an error jumps to it, F5 runs it in the terminal of the bottom panel; a Python program reads what is typed there.
- ⬜ Preferences and session are saved and reopened.
- ⬜ Printing to a PDF file.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Rounded corners (2026-12-25)

With ede-core it links edelib_gui and follows the rounded corners settings (`theme.rounded*`), read at start.
