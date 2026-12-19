# ede-core

edelib, the common library of EDE Desktop 3.0 (core and GUI), as shared libraries (`libedelib`, `libedelib_gui`, SONAME = major version), plus `edelib_dbus`, a header-only target (`edelib/SdbusFltk.h` and sdbus-c++), and the CMake package `ede-core` with the rules shared by all the component repositories.

The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede` repository, folder `docs/`. To work here this file and the code are enough; read `docs/` only if the task crosses components. An API change forces the dependants to be rebuilt: say so in the commit. Nobody raises a version by hand (see Version below).

## Depends on
- Patched FLTK 1.4 (`ede-fltk`) for `edelib_gui`; SQLite ≥ 3.37 (`Db.h`; STRICT tables), pugixml (part of the API: `Xml.h`), sdbus-c++ ≥ 2.0 (Debian sid package; on sd-bus) for `edelib_dbus`; wayland-client and wayland-scanner for `edelib_gui` (`single_instance()`).

## Build and test
```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build --output-on-failure && cmake --install build
```
The suite in Release **and** with ASan/UBSan (`ASAN_OPTIONS=detect_leaks=1`): 0 errors, 0 leaks.

## CMake package ede-core (`cmake/ede-coreConfig.cmake.in`, `cmake/EdeCore.cmake`)
- `find_package(ede-core REQUIRED)` gives `ede::edelib`, `ede::edelib_gui`, `ede::edelib_dbus` (sdbus-c++ plus the FLTK glue), `ede::fltk`, `ede::fltk_bare` (from `fltk-config`, first in the ede-core prefix). In a development series (odd minor) a component asks for no minimum version; `cmake/ede-coreConfigVersion.cmake.in` has the rule, which from a release series on is: same major version and not older than what is asked.
- `EDE_*_DIR` directories, default RPATH to the `lib` of ede-core, a minimal `config.h` (`PACKAGE_VERSION` and `EDE_SERIES` of the component that is built, `PREFIX`…).
- Functions: `ede_program()`, `ede_translation_strings()`, `ede_manual()` (system asciidoc), `ede_wayland_protocol()`, `ede_require_layer_shell()`.

## Version
- `project(edelib VERSION x.y.0)` in `CMakeLists.txt` is the only place where the series is written. The third digit is the number of commits since the tag `v<x.y>.0` (`cmake/EdeVersion.cmake`, function `ede_git_version()`); without git or tag it comes from `.ede-version` (tarballs) or is 0. Components get the same function through `EdeCore.cmake`, so their `config.h` carries their own version. CI needs `fetch-depth: 0`.
- `ede_program()` defines `EDE_PROGRAM_VERSION` (x.y.z of the program) and `EDE_APPLICATION(name)` answers `<program> --version` with `name x.y.z` before it starts anything (no display; it only looks at the first argument). Programs without `EDE_APPLICATION` (FLTK-only or C) do it themselves. The About dialogs show only the series, `EDE_SERIES` (x.y).

## Specification
- **Db** (`Db.h`, 8.1.2 of the compositor; plan in `ede/docs/08-compositor.md`, sections 3 and 12): the configuration in SQLite, the only EDE code that talks to SQLite. It sees together the package database (read-only, `PREFIX/share/ede/ede.db`, built at compile time with `ede-db-build` from `data/schema.sql` and `data/defaults.sql`) and the user's (`~/.config/ede/ede.db`, only what changes, and it overrides the package; created with its directory on the first open with write access). `get`/`get_long`/`list`, `set`/`unset`, `bindings`/`bind`/`unbind` (removing a package shortcut stores a row with an empty action). No `.conf` import, no `Config`. Keys of `defaults.sql` besides `keyboard.*`: `desktop.*`, `icons.*` and `panel.*` (8.1.3, used by `ede-desktop`, `ede-desktop-conf` and `ede-panel`). Queries always with parameters; defensive mode, no triggers. The schema (`data/schema.sql`, `PRAGMA user_version`) is embedded in the library at configure time. Separate tests, without FLTK: `run_db_tests` (`ctest -R edelib-db`). **Applier** `ede-compositor-apply [--package F] [--user F]`: reads `Db`, sends the compositor through its socket (`$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`) the `keyboard.*` as `set` and the shortcuts as `bind`, and ends with `ready` (also if the database cannot be read, so that the compositor does not wait); exit 0 all applied, 1 something rejected, 2 no connection. The compositor starts it (`--applier`); the end-to-end test is `ede-compositor/tests/applier.sh` (`EDE_CORE_TOOLS` = `build/tools` here).
- **Core**: Config (exact keys; reading never modifies; to be removed when the last program is migrated to `Db`), Resource (XDG), Run (`run_sync`/`run_async` with no length limit, quotes like a minimal shell, no expansions), `Util` (XDG directories, `dir_home`, `file_path`), `StrUtil` (trim and `stringtok` only), DesktopFile, MimeType (xdgmime), Xml (pugixml; accepts the old `<? xml` header), LabwcSession (labwc environment, SIGHUP to `LABWC_PID`; **frozen** with the labwc session), **CompositorSession** (3.3, 8.1.7: `compositor_session()`, `compositor_command()` through the compositor socket, `compositor_setting()`/`compositor_setting_set()` (user database + `set` to the compositor; for `keyboard.layout/variant/options` with no value the system keyboard is used, `/etc/default/keyboard`), `compositor_binding_set()`/`_remove()`; `ede-compositor-apply` also sends `pointer.*`, `touchpad.*` and `cursor.*`, and `defaults.sql` has no default layout), IconTheme per the specification (PNG, SVG, XPM; chosen theme → parents → edeneu → hicolor; Papirus by default).
- **GUI**: `edelib::Window` (reads `ede-settings.conf`; `foreign_callback_call("ede-settings")` reloads it), `EDE_APPLICATION` (app_id = program name), IconLoader, menus are FLTK 1.4's own `Fl_Menu_*` (the edelib copies were removed on 2026-12-19), MessageBox, ForeignCallback (abstract Unix sockets), `font_find()` (header-only `edelib/FontFind.h`: "face size" -> FLTK font and size). Wayland only. MessageBox: fixed size (`size_range(w, h, w, h)`); `message`/`alert`/`ask`/`input` are FLTK's own dialogs plus the themed icon and translated buttons (the icon goes into `fl_message_icon()` for one dialog and is restored); the `MessageBox` class stays only for what `fl_choice` cannot do (more than 3 buttons, the Enter button: `ede-files`, `ede-timedate`, `ede-dialog`) and is marked for review in `docs/edelib-inventory.md` section 2b; `password` and the `fl_*` pointers were removed on 2026-12-19. ⬜ VM test: the four dialogs on the real screen (icon size, button order, Enter).
- **Single instance** (`SingleInstance.h`, since 3.1): `single_instance(name, argc, argv)` at the start of `main()`. The first one reserves an abstract Unix socket (`edelib-single-instance/<uid>/<name>`, released by the kernel on exit, also on a crash) and serves it from the FLTK loop. A second start sends it its arguments (`single_instance_callback()`), asks the compositor to bring the window with that app_id to the front (wlr-foreign-toplevel-management, with its own Wayland connection: it restores it if minimised and activates it) and returns false so that it exits. `toplevel_raise(app_id, title)` raises a given window with the same protocol (FLTK 1.4 has no xdg-activation). If the socket fails it returns true (better two windows than none). Used by `ede-desktop-conf` and `ede-keyboard-conf`.
- **D-Bus (sdbus-c++, decision 2026-12-19; the `Edbus*` classes are gone)**: programs use sdbus-c++ directly; `edelib::SdbusFltk` (`edelib/SdbusFltk.h`) drives a connection from the FLTK loop (`getEventLoopPollData()` → `Fl::add_fd`/`Fl::add_timeout`, `processPendingEvent()`), no thread. A connection is not usable in the child of a `fork()` (probe, daemonize, then connect); nothing blocking in a callback.

## Pending
- `icon_chooser()` decodes all the icons of the size before it is shown, in a modal loop (with Papirus, ~19 000 SVG: minutes). `ede-desktop` no longer uses it (it has its own `IconPicker`); remove it or rewrite it the same way if nobody else needs it.
- Menus (branch `claude/menu-fltk14-migration`, 2026-12-19, decision of 2026-12-18 by Jose): the 11 edelib menu files (`edelib/Menu*.h`, `src/Menu*.cpp`, `Menu_add.cpp`, `Menu_global.cpp`, `MenuTooltip.cpp`) are removed and `ede-desktop`, `ede-applet-taskbar` and `ede-applet-start-menu` use `Fl_Menu_Bar`/`Fl_Menu_Button`/`Fl_Menu_Item`. An item's icon is an `Fl_Multi_Label` (image on the left, text on the right). Dropped: the tooltip of each menu item (FLTK 1.4 has none). `examples/menu.{cpp,fl}` removed. API change: the dependants were rebuilt against this version. Pending: the test on the real screen before merging the branch.
- The last FLTK-derived file is gone: `window_center_on_screen()` now lives in `src/Window.cpp`, with a note that it comes from FLTK (Copyright 1998-2006 by Bill Spitzak and others). The body uses only FLTK 1.4 calls.
- Single instance in the rest of the dialogs and configuration programs (doc 06, point 1).
- Point 5 of the dependency plan: done for File/Directory/FileTest (`std::filesystem`), Missing (glibc) and the standard parts of StrUtil; DirWatch only inotify.
- 4.3 (RAII): DesktopFile, MimeType, DirWatch, `MenuItem.cpp`.
- Icons: standard freedesktop names, own icons in hicolor too, `icon-theme.cache`.
- Unchecked `realloc` in `Missing.c` (scandir).
- XDG menu: parts not implemented (Merge*, Move, LegacyDir…).
- HiDPI: FLTK scale and icon sizes.
- References to equinox-project.org in `doc/Mainpage.dox` (decision on upstream pending, 2026-12-17).
- Maximise: solved by the own compositor (8.1.4); `size_range(w, h, w, h)` is respected there.

- Removed on 2026-12-19 (edelib slimming, `claude/edelib-slim`): the `Edbus*` classes (replaced by sdbus-c++), `Color` (FLTK's `fl_rgb_color`/`Fl::get_color`), `Regex` (`std::regex`; PCRE2 is no longer a dependency), `Functional`, `IconChooser`, `TempFile` (`mkstemp` in `Config::save`; ede-crasher has its own small `TempFile.h`), `FontCache` and `FontChooser` (replaced by `font_find()` and a plain font dialog in ede-desktop-conf) `DateTime` (`Date`, `Time`, `TimeZone`; ede-timedate has its own `Date.h` on `std::chrono`) `Directory`, `File`, `FileTest`, `Missing`, and `str_ends`/`str_tolower`/`str_toupper`/`str_hash`/`str_format` of `StrUtil` (replaced by `std::filesystem`, `std::fstream`, glibc and `std::string_view`; `dir_home` and `file_path` moved to `Util.h`) and their tests/examples.

## Tests in the VM
- ⬜ Real services over D-Bus: UPower (battery), logind (log out, shut down), timedated (ede-timedate).

## Rules
- Code comments and commit messages in English. Wayland only. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
