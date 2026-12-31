# ede-launch

Launcher (Run Program… and EDE launches) and the D-Bus service org.equinoxproject.Launch.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-bug-tools
- ede-terminal (the default terminal, at run time)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Terminal to run in: the preferred one, else `$EDE_LAUNCH_TERMINAL`, else the first installed of `known_terminals` (before 2026-12-23 the search ended with an empty name).
- The child inherits stdin/stdout/stderr; no limit on the arguments; an empty command = "not found".
- **Default programs (2026-12-31):** `ede-mimeapps.list` (installed to `share/applications`) names the EDE program of each file type; the user's `~/.config/mimeapps.list` wins. A file that is not a program (desktop icon, `ede-launch /path/file`) opens with it (`edelib/MimeApps.h`, shared with `ede-files`); before, it was run as a program and failed. A new program or type goes in its `.desktop` `MimeType` and in this list.
- Default preferred applications: ede-terminal, ede-web, ede-mail and ede-files (the `preferred.*` keys of the database; the last command of the Run dialog is `launcher.last_command`).
- Folders (2026-12-20): `ede-launch DIR...` and `ede-launch --launch file_manager [DIR...]` start the preferred file
  manager if it is installed, otherwise the first installed of `known_file_managers` (`ede-files` first); with none, an
  information box says so. The folders are passed as whole arguments (no splitting at spaces). Before, a folder was
  run as a program ("not an executable file"), so a folder on the desktop could not be opened. Callers that build a
  command for `run_async` must quote the path with `edelib::shell_quote()` (the desktop does).
- Browser (`--launch browser` and URLs): the preferred one if it is installed, otherwise the first installed of
  `known_browsers` (native Wayland browsers only). With none, an information box says that no web browser is
  installed. A preference that hands the URL back to `$BROWSER` (xdg-open, sensible-browser, ede-browser) is ignored,
  since it would start ede-launch again forever.
- `ede-browser` (installed in `bin`) runs `ede-launch --launch browser "$@"`; `startede-compositor` sets
  `BROWSER=ede-browser`, so sensible-browser and xdg-open (debian-reference, help links) come here. Before, with no
  DISPLAY, sensible-browser fell back to `www-browser` (w3m), which printed the page to the panel's log and exited 0:
  nothing on the screen.
- Translations: `locale/<lang>.po`, compiled with `ede_translations()` (ede-core; `EdeCore.cmake` defines `USE_NLS`, without which `_()` did nothing in any component) into
  `share/locale/<lang>/LC_MESSAGES/ede-launch.mo`. Spanish is complete.

## Pending

- xdg-activation as a replacement for startup-notification (FLTK 1.5).
- D-Bus name org.equinoxproject.* according to the decision on upstream (left pending by Jose, 2026-12-17).

## Tests in the VM

- ⬜ Run Program…
- ✅ Folders (2026-12-20, ede-sid headless): a folder with a space opens in `ede-files` as one argument; `--launch file_manager` with no folder; a preferred file manager that is not installed falls back to `ede-files`.
- ✅ Without a browser (2026-12-20, ede-sid): "Debian Reference" from the start menu and `ede-launch --launch browser URL`
  show the Spanish "no web browser is installed" box in es_ES.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
