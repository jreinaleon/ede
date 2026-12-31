# edelib inventory: what exists, so it is not written twice

Jose's request (2026-12-19): everything in edelib that has **no direct replacement** in FLTK 1.4, C++23 or a Debian library must be inventoried, because new applications will reuse it and the same code must not be written again.

**How to use it.** Before writing a helper in a component (paths, desktop files, icons, running a program, single instance, settings, dialogs, file watching, MIME types), look here. If something close exists, use or extend it. If you write something generic inside a component, add it to section 4 in the same commit. The usage numbers count components that include the header (`edelib/<Class>.h`); they were taken from the tree and go stale, so recount with `grep -rl 'edelib/<Class>.h'` when it matters.

## 1. Kept: no direct replacement

| Need | Header (class or functions) | Entry points | Used by | Notes |
|---|---|---|---|---|
| Owners for `FILE`, `popen()`, `DIR`, `malloc`ed memory and file descriptors | `Handle.h` | `FileHandle`, `PipeHandle`, `DirHandle`, `MallocPtr<T>`, `UniqueFd` | all | Header-only. Do not keep a raw handle that has to be closed by hand. |
| Program start-up, `--version`, NLS | `Ede.h`, `Nls.h` | `EDE_APPLICATION(name)`, `EDE_CONSOLE_APPLICATION(name)`, `ede_program()` in CMake, `nls_support_init` | 20 and 16 | Every program uses the macro: it initialises gettext, sets `LC_TIME` from the environment (dates in the user's language) and answers `--version`. Do not write your own `main` prologue. |
| Settings of the desktop (SQLite) | `Db.h` | `Db::open_default`, `get`, `get_long`, `set`, `unset`, `bind`/`unbind`/`bindings`, `exec_script`, `package_path`, `user_path`, `key_rules`, `key_rule`, `value_error` | 4 | The only place for configurable values (package database read-only, user database holds changes only). New settings go here, not in `.conf` files. Every database is listed in `databases.md`. |
| Settings in `.conf` files (old) | `Config.h`, `Resource.h` | `Config::get/set/load/save`, `Resource::load/save/get/set`, `Resource::find_config/find_data/find_in_config_dir` | 1 and 12 | Being replaced by `Db`; `Resource::find_data` is still the way to find files under `share/ede`. `DesktopFile` derives from `Config`. |
| XDG directories, home, programs in `PATH` | `Util.h` | `user_config_dir`, `user_data_dir`, `user_cache_dir`, `system_config_dirs`, `system_data_dirs`, `build_filename`, `dir_home`, `file_path` | 14 | Use these, never `getenv("HOME")` plus a string. `file_path(name)` finds a runnable program (the name itself or the first match in `$PATH`; `skip_link` ignores symbolic links). |
| Trim and split strings | `StrUtil.h` | `str_trim`, `str_trimleft`, `str_trimright` (for `char*` and `std::string`), `stringtok(container, str, delimiters)` | 10 | The standard library has no trim, and `stringtok` takes a set of delimiter characters and skips empty pieces. Everything else that was in `StrUtil` is standard now (section 3). |
| Run a program | `Run.h` | `run_sync`, `run_async`, `run_async_with_pid`, `shell_quote` | 14 | printf-style format, quotes like a minimal shell, no expansions, no length limit. The only sanctioned way to start a command (no `system()` with user text). Put a path or other user text in a command through `shell_quote()` (one word, spaces and quotes kept). |
| `.desktop` files | `DesktopFile.h` | `load`, `save`, `create_new`, `name`, `generic_name`, `comment`, `icon`, `exec`, `try_exec`, `path`, `url`, `mime_type`, `no_display`, `hidden`, `terminal`, `only_show_in`, `not_show_in`, setters | 6 | Localised keys supported. Used for menus, autostart, launcher, tips. |
| Icon themes (specification) | `IconTheme.h`, `IconLoader.h` | `IconLoader::init/get/get_path/set/reload/set_fallback_icon`, `IconTheme::find_icon/query_icons` | 10 and 4 | Resolves chosen theme, parents, `edeneu`, `hicolor`; PNG, SVG, XPM; keeps a cache of `Fl_Shared_Image`. Panel, menus, tray and file manager share it. |
| Toolbar and icons on buttons | `ToolBar.h` | `ToolBar` (`add`, `add_text`, `gap`, `take`, `finish`), `button_icon(widget, name, size)` | new (2026-12-23) | Freedesktop icon names; falls back to text. Use it instead of placing toolbar buttons by hand or FLTK `@` symbols. |
| Default program of a MIME type | `MimeApps.h` (header only) | `mimeapps::find(types, path)` | 2 (ede-launch, ede-files) | The freedesktop `mimeapps.list` rules; use it instead of running `xdg-open`. |
| MIME types | `MimeType.h` | `set(file)`, `type`, `comment`, `subclass_of`, `icon_name` | 1 (ede-files) | Wraps the bundled xdgmime. No library in Debian covers the same with a C++ API we want; shared-mime-info data is read. Reuse it for any "open with" or file icon. Candidate to be replaced by GIO/libmagic only if Jose decides; not audited. |
| Watch directories | `DirWatch.h` | `DirWatch::init/add/remove/callback/notifier` | 2 | inotify through the FLTK loop. Used by the start menu (reload on install) and the file manager. Reuse for any "rescan when the folder changes". |
| The user's media folders (`user-dirs.dirs`) | `UserDirs.h` | `user_media_dir(variable, name, home, config_home)` | 2 (ede-screenshot, ede-camera) | Header-only. |
| One instance per program | `SingleInstance.h` | `single_instance`, `single_instance_callback`, `toplevel_raise` | 5 | Raises the existing window by `app_id` through the compositor. |
| Tell other programs to reload | `ForeignCallback.h` | `foreign_callback_add/remove/call` | 5 | Abstract Unix sockets; `foreign_callback_call("ede-settings")` makes every `edelib::Window` reload its settings. |
| Compositor IPC | `CompositorSession.h` | `compositor_session`, `compositor_command`, `compositor_setting`, `compositor_setting_set`, `compositor_binding_set/remove`, `system_keyboard`, `cursor_theme_sizes`, `cursor_theme_default` | 5 | The only door to the own compositor for what Wayland protocols do not give. Never open the socket by hand. |
| labwc session (frozen) | `LabwcSession.h` | `labwc_environment_get/set`, `labwc_reconfigure`, `wayland_session`, `session_keyboard_layout` | 2 | Frozen with the labwc session; do not extend. |
| Window base class | `Window.h`, `WindowUtils.h` | `edelib::Window` (reads the `theme.*` keys), `window_center_on_screen` | 16 and 13 | Every EDE window derives from it so theme and font follow the desktop. |
| Dialogs | `MessageBox.h` | `edelib::message/alert/ask/input` (FLTK dialogs with the themed icon; about 60 calls in 19 components), `MessageBox` class (`add_button`, `set_theme_icon`, `set_icon_from_type`, input field, `run`; 4 direct users) | 19 | The functions call `fl_message`, `fl_alert`, `fl_choice` and `fl_input` and only add the themed icon (put in `fl_message_icon()` for one dialog) and the translated buttons. The class stays for what `fl_choice` cannot do: more than three buttons and the Enter button. See section 2b. Removed on 2026-12-19, with no caller: `password`, the `fl_*` compatibility pointers, callbacks on buttons and every method not listed here. |
| Scrollable expanding group | `ExpandableGroup.h` | `add`, `clear`, `reposition_childs` | 2 | Used by the file manager and the control centre. |
| XML | `Xml.h` | `xml_load_file`, `xml_save_file` (pugixml) | 2 | Accepts the old `<? xml` header; menus and appearance files. |
| 12 or 24 hour clock | `ClockFormat.h` | `clock_24_hours(db)`, `clock_locale_24_hours`, `clock_time_format(h24, seconds)`, `EDELIB_CLOCK_FORMAT_KEY`, `EDELIB_CLOCK_FORMAT_CHANGED` | 2 (ede-timedate, ede-applet-clock) | Header-only. Any program that shows the time of day must use it. |
| Screen brightness of the backlight | `Backlight.h` | `backlight_read(percent)`, `backlight_set(percent)`, `backlight_change(delta)` | 2 (ede-applet-brightness, ede-screensaver-conf) | Header-only, runs `brightnessctl`; false without it or without a backlight. |
| Any image as RGB; rotate, flip and crop | `ImageOps.h` | `image_to_rgb(img)`, `image_rotate90(img, clockwise)`, `image_rotate180`, `image_flip(img, horizontal)`, `image_crop(img, x, y, w, h)` | 1 (ede-image-view) | Header-only, on `Fl_RGB_Image`; each returns a new image (caller owns it). |
| A size in bytes as text | `SizeFormat.h` | `format_size(bytes)` ("1.5 KiB") | 2 (ede-sysmon, ede-diskusage) | Header-only. `ede-archive` and `ede-removable-media` still have private copies. |
| The path of a dropped or given address | `LocalPath.h` | `local_path(text)`: a plain path or a local `file://` URI | 3 (ede-diff, ede-docview, ede-archive) | Header-only. `ede-editor-core` still has its own. |
| Text folded for searching (lower case, no accents) | `Fold.h` | `fold(text)` | 2 (ede-charmap, ede-notes) | Header-only. ASCII and Latin-1 letters. |
| A program run from a window without blocking | `Child.h` | `Child` (no shell; input, output and errors, `poll()`, `interrupt()`, `stop()`, `exit_code()`, `set_output_limit()`, `truncated()`), `have_program(name)` | 3 (ede-screenshot, ede-colorpicker, ede-diff) | Header-only. Only the last 64 KiB of output are kept unless the caller sets another limit. `ede-archive`'s `Job` and others in section 4 are older private versions. |
| Font by name | `FontFind.h` | `font_find("face size", font, size)` | 2 | Header-only. Parses the `label_fontname` setting. |
| D-Bus in the FLTK loop | `SdbusFltk.h` | `edelib::SdbusFltk` (sdbus-c++ connection driven by `Fl::add_fd`/`Fl::add_timeout`) | 3 | Use it for every D-Bus connection; never a thread or a second loop. |
| Logging and checks | `Debug.h` | `E_DEBUG`, `E_WARNING`, `E_FATAL`, `E_ASSERT`, `E_RETURN_IF_FAIL`, `E_RETURN_VAL_IF_FAIL` | 20 | |

## 2. Still in edelib with a partial equivalent, on purpose

| Header | Nearest equivalent | Why it stays |
|---|---|---|
| `MessageBox.h` | `fl_message` family | No themed icons, at most 3 buttons, no choice of the Enter button. |
| `Window.h` | `Fl_Double_Window` | Reloads the desktop settings. |
| `Config.h` | `Fl_Preferences` | Other file format; goes when the last program uses `Db`. |

## 2b. To review: can the `MessageBox` class go too?

Marked on 2026-12-19 at Jose's request: the class is the only part of the dialogs still not on FLTK, and some of the four users may be redesigned without losing functionality. Each one needs a decision (and a look on the real screen) before the class is removed:

| User | What it needs that `fl_choice` lacks | Possible redesign |
|---|---|---|
| `ede-files`, `fileops.cpp` `ede_choice_alert` (many calls) | Warning icon (solved by the icon helper); all but one call have 2 or 3 buttons | Only the "file exists" question has 4 buttons (Overwrite, Overwrite all, Skip, Skip all). Could be 3 buttons plus a check box, or a first question (Overwrite/Skip/Cancel) with "apply to all" asked afterwards. |
| `ede-files`, `efiler.cpp` (run an executable) | "No" must be the Enter button | With `fl_choice` Enter always picks the second button: swap the order so the safe answer is second, or ask with the safe answer as the only default. |
| `ede-timedate`, `cb_Close` | None: 2 buttons and a warning icon | Move to `fl_choice` with the icon helper. |
| `ede-dialog` | 3 buttons and an input field in one dialog; the exit codes and the text printed are its interface for scripts | Probably stays, or each mode moves to `fl_choice_n`/`fl_input_str`/`fl_password_str` if the exit codes are kept. |

Open point: the icon helper is private to `MessageBox.cpp`. Moving `ede-timedate` and `ede-files` to `fl_choice` needs it public (a small `choice()` next to `ask()`).

## 3. Already gone: use this instead

| Removed | Use |
|---|---|
| `Edbus*` | sdbus-c++ with `edelib::SdbusFltk` |
| `Menu*` classes | `Fl_Menu_Bar`, `Fl_Menu_Button`, `Fl_Menu_Item`, `Fl_Multi_Label` for icons |
| `Color`, `Regex`, `Functional`, `IconChooser`, `TempFile` | `fl_rgb_color`/`Fl::get_color`, `std::regex`, `std::ranges`, nothing, `mkstemp` |
| `FontCache`, `FontChooser` | `font_find()` and the plain dialog (section 4) |
| `DateTime` (`Date`, `Time`, `TimeZone`) | `std::chrono`; `Date.h` of ede-timedate for a calendar (section 4) |
| `Directory` (`dir_exists`, `dir_create`, `dir_create_with_parents`, `dir_remove`, `dir_rename`, `dir_empty`, `dir_current`) | `std::filesystem::is_directory`, `create_directory`, `create_directories`, `remove`, `rename`, `is_empty`, `current_path`; always the overloads with `std::error_code` |
| `dir_list` | `std::filesystem::directory_iterator`; it does not sort or hide dotfiles, so sort and skip names starting with a dot (section 4) |
| `FileTest` (`file_test`) | `std::filesystem::exists`, `is_regular_file`, `is_directory`, `is_symlink`; for readable, writable and executable `access(path, R_OK/W_OK/X_OK)` |
| `File` (`FIO_*`, `file_remove`, `file_rename`, `file_copy`) | `std::fstream`, `std::filesystem::remove`, `rename`, `copy_file` (or `unlink`/`rename` of C) |
| `StrUtil`: `str_ends`, `str_tolower`, `str_toupper`, `str_hash`, `str_format` | `std::string_view::ends_with`, `tolower` per character, `std::hash`, `std::format` (or `snprintf` when the format string is translated and uses `%s`) |
| `Missing` (`edelib_setenv`, `edelib_strlcpy`, `edelib_scandir`, `edelib_daemon`…) | `setenv`, `unsetenv`, `strlcpy`, `strlcat`, `strndup`, `scandir`, `daemon` of glibc |
| `E_DIR_SEPARATOR`, `E_DIR_SEPARATOR_STR` | the literal `'/'` and `"/"` (Linux only) |

## 4. Reusable code that lives inside a component

These are generic, but they are not in edelib. If a second program needs one, move it to edelib in that commit (and remove the private copy).

| Where | What | Reuse for |
|---|---|---|
| `settings/tools/ede-timedate/Date.h` | `Date` on `std::chrono` (valid dates, days in month, day of week, first day of the week and names by locale, comparison) | Any calendar, date picker or date arithmetic. |
| `session/ede-bug-tools/ede-crasher/TempFile.h` | `TempFile` (create, close, unlink, auto delete) | A temporary file that must survive a crash handler. |
| `base/ede-core/src/IconTheme.cpp` and `session/ede-autostart/ede-autostart.cpp` | `list_dir(dir, list)`: visible entries with their full path, sorted by name | Any "read this folder" code. Two private copies of 15 lines; if a third appears, put it in `Util.h`. |
| `settings/tools/ede-desktop-conf/ede-desktop-conf.cpp` | `choose_font(font, size)` (modal list drawn in each font plus size spinner) | Any font setting (panel font, clock font). |
| `base/ede-office-core` (libraries `ede::edesheet` and `ede::edemark`, used with `find_package`) | `csv_parse`, `csv_write`, `parse_number`, `format_number` (never depend on the locale), `sheet_evaluate`, `markdown_to_html` | CSV files, formulas, a Markdown preview. |
| `base/ede-office-core/writer/markdown.cpp` | `run_gnuplot`: runs a program with no shell and kills it after a time limit (private) | A command that may hang; `run_sync` of `Run.h` has no time limit. |
| `base/ede-bluetooth-core` (`ede::bluez`) | `edblue::spawn` and `edblue::printable`, copies of those of `ede-network-core` | Candidates to move to edelib |
| `apps/ede-archive/core/job.h` | `Job` (a program with no shell and no terminal, input, output and errors read from the window's loop, cancel), `conflicts`/`merge` (move a tree into another without overwriting or following links) | Running a long command from a window; copying a tree safely. |
| `base/ede-network-core` (`ede::nmclient`) | `ednet::spawn` (a program with its arguments, no shell, not waited for), `ednet::printable` (text from outside made safe UTF-8) | Starting a program with a name that comes from outside; `run_async` of `Run.h` takes a format string. |
| `apps/ede-sysmon/core/proc.h` | `read_file` (a file of `/proc`, with a limit), `parse_mounts` | Reading the mounted filesystems. |
| `apps/ede-diskusage/core/scan.h` | `diskusage::scan` (size of a folder tree as `du` counts it, without following links or leaving the filesystem, cancellable), `printable` | Folder sizes (properties of a folder in the file manager). |
| `apps/ede-disks/core/model.h`, `ops.h` | `disks::read_disks` (udisks2's objects as disks, partitions and free space), `disks::Client` (its operations, asynchronous), `printable`. `ede-removable-media` has its own smaller reader. | Anything else that needs udisks2. |
| `apps/ede-find/core/find.h` | `find::Search` (find or plocate with no shell, results read from the window's loop, stop), `printable` | Searching files from another program |
| `apps/ede-charmap/core/chars.h` | `utf8`, `code_points` (checked UTF-8 decoding), `read_recent`/`write_recent` | Character names, recently used lists. |
| `base/ede-menu-core` (`ede::menu`) | `xdg_menu_tree` (the XDG menu as data: menus, entries, hidden ones too) | Anything that lists the installed programs as the start menu does. |

## 5. Keeping it true

- Adding, moving or removing a public edelib class: update sections 1 to 3 in the same commit, as the component rules ask for `CLAUDE.md`.
- Writing something generic inside a component: add it to section 4.
- `edelib-usage.md` is the older, per-function analysis (it still lists removed classes); this file is the one to read first.
