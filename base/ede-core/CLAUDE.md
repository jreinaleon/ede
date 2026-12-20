# ede-core

edelib, the common library of EDE Desktop 3.0 (core, GUI and D-Bus), as shared libraries (`libedelib`, `libedelib_gui`, `libedelib_dbus`, SONAME = major version), and the CMake package `ede-core` with the rules shared by all the component repositories.

The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede` repository, folder `docs/`. To work here this file and the code are enough; read `docs/` only if the task crosses components. An API change forces the dependants to be rebuilt: say so in the commit. Nobody raises a version by hand (see Version below).

## Depends on
- Patched FLTK 1.4 (`ede-fltk`) for `edelib_gui`; PCRE2, SQLite ≥ 3.37 (`Db.h`; STRICT tables), pugixml (part of the API: `Xml.h`), libsystemd (sd-bus) for `edelib_dbus`; wayland-client and wayland-scanner for `edelib_gui` (`single_instance()`).

## Build and test
```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build --output-on-failure && cmake --install build
```
The suite in Release **and** with ASan/UBSan (`ASAN_OPTIONS=detect_leaks=1`): 0 errors, 0 leaks. The `EdbusRoundTrip` test needs `dbus-daemon` (it is skipped without it).

## CMake package ede-core (`cmake/ede-coreConfig.cmake.in`, `cmake/EdeCore.cmake`)
- `find_package(ede-core REQUIRED)` gives `ede::edelib`, `ede::edelib_gui`, `ede::edelib_dbus` (if sd-bus is there), `ede::fltk`, `ede::fltk_bare` (from `fltk-config`, first in the ede-core prefix). In a development series (odd minor) a component asks for no minimum version; `cmake/ede-coreConfigVersion.cmake.in` has the rule, which from a release series on is: same major version and not older than what is asked.
- `EDE_*_DIR` directories, default RPATH to the `lib` of ede-core, a minimal `config.h` (`PACKAGE_VERSION` and `EDE_SERIES` of the component that is built, `PREFIX`…).
- Functions: `ede_program()`, `ede_translation_strings()`, `ede_manual()` (system asciidoc), `ede_wayland_protocol()`, `ede_require_layer_shell()`.

## Version
- `project(edelib VERSION x.y.0)` in `CMakeLists.txt` is the only place where the series is written. The third digit is the number of commits since the tag `v<x.y>.0` (`cmake/EdeVersion.cmake`, function `ede_git_version()`); without git or tag it comes from `.ede-version` (tarballs) or is 0. Components get the same function through `EdeCore.cmake`, so their `config.h` carries their own version. CI needs `fetch-depth: 0`.
- `ede_program()` defines `EDE_PROGRAM_VERSION` (x.y.z of the program) and `EDE_APPLICATION(name)` answers `<program> --version` with `name x.y.z` before it starts anything (no display; it only looks at the first argument). Programs without `EDE_APPLICATION` (FLTK-only or C) do it themselves. The About dialogs show only the series, `EDE_SERIES` (x.y).

## Specification
- **Db** (`Db.h`, 8.1.2 of the compositor; plan in `ede/docs/08-compositor.md`, sections 3 and 12): the configuration in SQLite, the only EDE code that talks to SQLite. It sees together the package database (read-only, `PREFIX/share/ede/ede.db`, built at compile time with `ede-db-build` from `data/schema.sql` and `data/defaults.sql`) and the user's (`~/.config/ede/ede.db`, only what changes, and it overrides the package; created with its directory on the first open with write access). `get`/`get_long`/`list`, `set`/`unset`, `bindings`/`bind`/`unbind` (removing a package shortcut stores a row with an empty action). No `.conf` import, no `Config`. Keys of `defaults.sql` besides `keyboard.*`: `desktop.*`, `icons.*` and `panel.*` (8.1.3, used by `ede-desktop`, `ede-desktop-conf` and `ede-panel`). Queries always with parameters; defensive mode, no triggers. The schema (`data/schema.sql`, `PRAGMA user_version`) is embedded in the library at configure time. Separate tests, without FLTK: `run_db_tests` (`ctest -R edelib-db`). **Applier** `ede-compositor-apply [--package F] [--user F]`: reads `Db`, sends the compositor through its socket (`$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`) the `keyboard.*`, `pointer.*`, `touchpad.*`, `cursor.*`, `output.*`, `decoration.*`, `window.*` and `workspace.*` (names of the workspaces and `workspace.notice_ms`) as `set` and the shortcuts as `bind`, and ends with `ready` (also if the database cannot be read, so that the compositor does not wait); exit 0 all applied, 1 something rejected, 2 no connection. The compositor starts it (`--applier`); the end-to-end test is `ede-compositor/tests/applier.sh` (`EDE_CORE_TOOLS` = `build/tools` here).
- **Core**: Config (exact keys; reading never modifies; to be removed when the last program is migrated to `Db`), Resource (XDG), Run (`run_sync`/`run_async` with no length limit, quotes like a minimal shell, no expansions), File, DesktopFile, MimeType (xdgmime), Regex (PCRE2), DateTime, Xml (pugixml; accepts the old `<? xml` header), LabwcSession (labwc environment, SIGHUP to `LABWC_PID`; **frozen** with the labwc session), **CompositorSession** (3.3, 8.1.7: `compositor_session()`, `compositor_command()` through the compositor socket, `compositor_setting()`/`compositor_setting_set()` (user database + `set` to the compositor; for `keyboard.layout/variant/options` with no value the system keyboard is used, `/etc/default/keyboard`), `compositor_binding_set()`/`_remove()`; `ede-compositor-apply` also sends `pointer.*`, `touchpad.*` and `cursor.*`, and `defaults.sql` has no default layout), IconTheme per the specification (PNG, SVG, XPM; chosen theme → parents → edeneu → hicolor; Papirus by default).
- **GUI**: `edelib::Window` (reads `ede-settings.conf`; `foreign_callback_call("ede-settings")` reloads it), `EDE_APPLICATION` (app_id = program name), IconLoader, menus on top of FLTK's, MessageBox, ForeignCallback (abstract Unix sockets), font and icon choosers. Wayland only. MessageBox: fixed size (`size_range(w, h, w, h)`); in `input()` and `password()` the OK is an `Fl_Return_Button` (Enter in the field confirms).
- **Single instance** (`SingleInstance.h`, since 3.1): `single_instance(name, argc, argv)` at the start of `main()`. The first one reserves an abstract Unix socket (`edelib-single-instance/<uid>/<name>`, released by the kernel on exit, also on a crash) and serves it from the FLTK loop. A second start sends it its arguments (`single_instance_callback()`), asks the compositor to bring the window with that app_id to the front (wlr-foreign-toplevel-management, with its own Wayland connection: it restores it if minimised and activates it) and returns false so that it exits. `toplevel_raise(app_id, title)` raises a given window with the same protocol (FLTK 1.4 has no xdg-activation). If the socket fails it returns true (better two windows than none). Used by `ede-desktop-conf` and `ede-keyboard-conf`.
- **D-Bus (Edbus on sd-bus)**: each `EdbusConnection` with its own private connection; a single filter and `AddMatch`; integration with `Fl::add_fd`; arrays of basic types keep their type; a connection is not usable in the child of a `fork()`; nothing blocking in a callback.

## Pending
- `icon_chooser()` decodes all the icons of the size before it is shown, in a modal loop (with Papirus, ~19 000 SVG: minutes). `ede-desktop` no longer uses it (it has its own `IconPicker`); remove it or rewrite it the same way if nobody else needs it.
- The menu classes (`edelib/Menu{Bar,Base,Button,Item}.h`, `src/Menu{Bar,Base,Button,Item}.cpp`, `Menu_add.cpp`, `Menu_global.cpp`) are forks of the FLTK 1.x menus with the FLTK copyright (Bill Spitzak and others, LGPL 2+) and one addition: an image per menu item. FLTK 1.4.3 already has `Fl_Menu_Bar`, `Fl_Menu_Button`, `Fl_Menu_Item`, `Fl_Menu_::add` and images in items (`Fl_Multi_Label`). Decision of 2026-12-18 (Jose): **remove these 11 files** and migrate `ede-desktop`, `ede-applet-taskbar` and `ede-applet-start-menu` to FLTK's own classes, in a branch of its own, tested on the real screen. Until then they get no SPDX header (they are going away); the SPDX pass skips them.
- `MenuTooltip.cpp` (FLTK 1998-2011 and edelib 2012) and `WindowUtils.cpp` (`window_center_on_screen`, FLTK 1998-2006 and edelib 2009-2011) also carry the FLTK copyright. Undecided: move their functions into edelib proper or find FLTK replacements (check whether `Fl_Tooltip` covers `MenuTooltip`).
- Single instance in the rest of the dialogs and configuration programs (doc 06, point 1).
- Point 5 of the dependency plan, little by little: File/Directory/FileTest/TempFile → `std::filesystem`; DateTime → `std::chrono`; Debug/StrUtil/Functional/Missing → standard; DirWatch only inotify.
- 4.3 (RAII): DesktopFile, MimeType, DirWatch, TempFile, `EdbusData`, `MenuItem.cpp`.
- Icons: standard freedesktop names, own icons in hicolor too, `icon-theme.cache`.
- Unchecked `realloc` in `Missing.c` (scandir).
- XDG menu: parts not implemented (Merge*, Move, LegacyDir…).
- Empty arrays and dictionaries of compound types in Edbus.
- HiDPI: FLTK scale and icon sizes.
- References to equinox-project.org in `doc/Mainpage.dox` (decision on upstream pending, 2026-12-17).
- Maximise: solved by the own compositor (8.1.4); `size_range(w, h, w, h)` is respected there.

## Tests in the VM
- ⬜ Real services over D-Bus: UPower (battery), logind (log out, shut down), timedated (ede-timedate).

## Rules
- Code comments and commit messages in English. Wayland only. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
