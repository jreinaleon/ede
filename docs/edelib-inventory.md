# edelib inventory: what exists, so it is not written twice

Jose's request (2026-12-19): everything in edelib that has **no direct replacement** in FLTK 1.4, C++23 or a Debian library must be inventoried, because new applications will reuse it and the same code must not be written again.

**How to use it.** Before writing a helper in a component (paths, desktop files, icons, running a program, single instance, settings, dialogs, file watching, MIME types), look here. If something close exists, use or extend it. If you write something generic inside a component, add it to section 4 in the same commit. The usage numbers count components that include the header (`edelib/<Class>.h`); they were taken from the tree and go stale, so recount with `grep -rl 'edelib/<Class>.h'` when it matters.

## 1. Kept: no direct replacement

| Need | Header (class or functions) | Entry points | Used by | Notes |
|---|---|---|---|---|
| Program start-up, `--version`, NLS | `Ede.h`, `Nls.h` | `EDE_APPLICATION(name)`, `EDE_CONSOLE_APPLICATION(name)`, `ede_program()` in CMake, `nls_support_init`, `nls_locale_to_c`/`nls_locale_from_c` | 20 and 16 | Every program uses the macro: it initialises gettext and answers `--version`. Do not write your own `main` prologue. |
| Settings of the desktop (SQLite) | `Db.h` | `Db::open_default`, `get`, `get_long`, `set`, `unset`, `bind`/`unbind`/`bindings`, `exec_script`, `package_path`, `user_path` | 4 | The only place for configurable values (package database read-only, user database holds changes only). New settings go here, not in `.conf` files. |
| Settings in `.conf` files (old) | `Config.h`, `Resource.h` | `Config::get/set/load/save`, `Resource::load/save/get/set`, `Resource::find_config/find_data/find_in_config_dir` | 1 and 12 | Being replaced by `Db`; `Resource::find_data` is still the way to find files under `share/ede`. `DesktopFile` derives from `Config`. |
| XDG directories | `Util.h` | `user_config_dir`, `user_data_dir`, `user_cache_dir`, `system_config_dirs`, `system_data_dirs`, `build_filename` | 9 | Use these, never `getenv("HOME")` plus a string. |
| Run a program | `Run.h` | `run_sync`, `run_async`, `run_async_with_pid` | 14 | printf-style format, quotes like a minimal shell, no expansions, no length limit. The only sanctioned way to start a command (no `system()` with user text). |
| `.desktop` files | `DesktopFile.h` | `load`, `save`, `create_new`, `name`, `generic_name`, `comment`, `icon`, `exec`, `try_exec`, `path`, `url`, `mime_type`, `no_display`, `hidden`, `terminal`, `only_show_in`, `not_show_in`, setters | 6 | Localised keys supported. Used for menus, autostart, launcher, tips. |
| Icon themes (specification) | `IconTheme.h`, `IconLoader.h` | `IconLoader::init/get/get_path/set/reload/set_fallback_icon`, `IconTheme::find_icon/query_icons` | 10 and 4 | Resolves chosen theme, parents, `edeneu`, `hicolor`; PNG, SVG, XPM; keeps a cache of `Fl_Shared_Image`. Panel, menus, tray and file manager share it. |
| MIME types | `MimeType.h` | `set(file)`, `type`, `comment`, `subclass_of`, `icon_name` | 1 (ede-files) | Wraps the bundled xdgmime. No library in Debian covers the same with a C++ API we want; shared-mime-info data is read. Reuse it for any "open with" or file icon. Candidate to be replaced by GIO/libmagic only if Jose decides; not audited. |
| Watch directories | `DirWatch.h` | `DirWatch::init/add/remove/callback/notifier` | 2 | inotify through the FLTK loop. Used by the start menu (reload on install) and the file manager. Reuse for any "rescan when the folder changes". |
| One instance per program | `SingleInstance.h` | `single_instance`, `single_instance_callback`, `toplevel_raise` | 5 | Raises the existing window by `app_id` through the compositor. |
| Tell other programs to reload | `ForeignCallback.h` | `foreign_callback_add/remove/call` | 5 | Abstract Unix sockets; `foreign_callback_call("ede-settings")` makes every `edelib::Window` reload its settings. |
| Compositor IPC | `CompositorSession.h` | `compositor_session`, `compositor_command`, `compositor_setting`, `compositor_setting_set`, `compositor_binding_set/remove`, `system_keyboard` | 5 | The only door to the own compositor for what Wayland protocols do not give. Never open the socket by hand. |
| labwc session (frozen) | `LabwcSession.h` | `labwc_environment_get/set`, `labwc_reconfigure`, `wayland_session`, `session_keyboard_layout` | 2 | Frozen with the labwc session; do not extend. |
| Window base class | `Window.h`, `WindowUtils.h` | `edelib::Window` (reads `ede-settings.conf`), `window_center_on_screen` | 16 and 13 | Every EDE window derives from it so theme and font follow the desktop. |
| Dialogs | `MessageBox.h` | `edelib::message/alert/ask/input/password`, `MessageBox` class with `add_button`, themed icons | 15 | FLTK's `fl_message` family does not do themed icons or custom buttons. |
| Scrollable expanding group | `ExpandableGroup.h` | `add`, `clear`, `reposition_childs` | 2 | Used by the file manager and the control centre. |
| XML | `Xml.h` | `xml_load_file`, `xml_save_file` (pugixml) | 2 | Accepts the old `<? xml` header; menus and appearance files. |
| Font by name | `FontFind.h` | `font_find("face size", font, size)` | 2 | Header-only. Parses the `label_fontname` setting. |
| D-Bus in the FLTK loop | `SdbusFltk.h` | `edelib::SdbusFltk` (sdbus-c++ connection driven by `Fl::add_fd`/`Fl::add_timeout`) | 3 | Use it for every D-Bus connection; never a thread or a second loop. |
| Logging and checks | `Debug.h` | `E_DEBUG`, `E_WARNING`, `E_FATAL`, `E_ASSERT`, `E_RETURN_IF_FAIL`, `E_RETURN_VAL_IF_FAIL` | 20 | |

## 2. Still in edelib, replacement planned or pending

| Header | Replacement | Why it is still here |
|---|---|---|
| `Directory.h`, `File.h`, `FileTest.h`, directory helpers | `std::filesystem` | Proposed in `edelib-audit.md`; not removed yet. Do not use them in new code: use `std::filesystem`. |
| `StrUtil.h` | `std::format`, `std::string` | Same. |
| `Missing.h` | modern glibc | Compatibility shims; check with grep before removing. |
| `DateTime.h` | `std::chrono` | Removed on the branch `claude/calendar-chrono` (ede-timedate has its own `Date.h`). |

## 3. Already gone: use this instead

| Removed | Use |
|---|---|
| `Edbus*` | sdbus-c++ with `edelib::SdbusFltk` |
| `Menu*` classes | `Fl_Menu_Bar`, `Fl_Menu_Button`, `Fl_Menu_Item`, `Fl_Multi_Label` for icons |
| `Color`, `Regex`, `Functional`, `IconChooser`, `TempFile` | `fl_rgb_color`/`Fl::get_color`, `std::regex`, `std::ranges`, nothing, `mkstemp` |
| `FontCache`, `FontChooser` | `font_find()` and the plain dialog (section 4) |

## 4. Reusable code that lives inside a component

These are generic, but they are not in edelib. If a second program needs one, move it to edelib in that commit (and remove the private copy).

| Where | What | Reuse for |
|---|---|---|
| `settings/tools/ede-timedate/Date.h` | `Date` on `std::chrono` (valid dates, days in month, day of week, names by locale, comparison) | Any calendar, date picker or date arithmetic. |
| `session/ede-bug-tools/ede-crasher/TempFile.h` | `TempFile` (create, close, unlink, auto delete) | A temporary file that must survive a crash handler. |
| `settings/tools/ede-desktop-conf/ede-desktop-conf.cpp` | `choose_font(font, size)` (modal list drawn in each font plus size spinner) | Any font setting (panel font, clock font). |

## 5. Keeping it true

- Adding, moving or removing a public edelib class: update sections 1 to 3 in the same commit, as the component rules ask for `CLAUDE.md`.
- Writing something generic inside a component: add it to section 4.
- `edelib-usage.md` is the older, per-function analysis (it still lists removed classes); this file is the one to read first.
