# edelib audit: which public functions are used

Question from Jose (2026-12-19): how many functions does edelib have, and how many does nothing use? This document is the result. It is a **static estimate by name**, not a proof; read the limits first.

## Method

1. Exported symbols (`nm -DC --defined-only`) of `libedelib`, `libedelib_gui` and `libedelib_dbus` 2.99.0, built from `main`. Overloads are merged: one entry per `Class::name`. Templates and `__`-names are skipped. That gives 372 functions and methods, plus 64 constructors, destructors and operators judged by use of their class.
2. For each one, a search for the whole word `name` in files that also mention the class name (comments removed), in four groups of files:
   - **used**: any source of the other EDE components (apps, panel, desktop, session, settings, games, applets, tools). `original/` is not counted.
   - **internal**: only other files of edelib itself (`base/ede-core/src`, `edelib/`), not the class's own files.
   - **own class only**: only the class's own `.cpp` and header call it (it is a helper of that class).
   - **examples/tests only**: only `base/ede-core/{examples,test,tools}`.
   - **unused**: found nowhere but its declaration and definition.

## Totals (372 functions and methods)

| Library | used by EDE | only inside edelib | own class only | examples/tests only | unused |
|---|---|---|---|---|---|
| libedelib | 110 | 57 | 5 | 14 | 12 |
| libedelib_gui | 52 | 17 | 14 | 0 | 10 |
| libedelib_dbus | 51 | 10 | 4 | 8 | 8 |
| **Total** | **213** | **84** | **23** | **22** | **30** |

So 213 (57%) are called by some EDE program. 84 more are needed by edelib itself. The ones that could go are the 30 unused ones and, with a decision, the 22 used only by examples and tests: **52 functions, 14%**.

## Limits of the estimate

- It matches names, not types. A common name (`size`, `get`) can look used because of another class; so **used is an upper bound** and **unused is reliable**.
- Virtual functions and callbacks that FLTK or D-Bus call by themselves can look unused; each unused entry below was checked by name only.
- A program that is not in this repository (a third-party applet, a user's script) could call something listed as unused. The `ede-panel` applet SDK is public.
- The libraries are from `main`: after `claude/menu-fltk14-migration` is merged, the menu classes of `libedelib_gui` are gone and the numbers change.
- Not counted: the 64 constructors, destructors and operators. Of those, 10 belong to classes nobody uses (see below).

## Unused (30) and candidates to remove

Nothing in EDE calls these. **Nothing has been removed**; every line is a proposal for Jose to decide.

| Library | Class | Unused functions |
|---|---|---|
| libedelib | `DesktopFile` | `mime_type`, `set_generic_name`, `set_mime_type`, `set_no_display`, `set_try_exec`, `set_type`, `set_url` |
| libedelib | `File` | `eof` |
| libedelib | `IconTheme` | `example_icon`, `stylized_theme_name`, `theme_name` |
| libedelib | `MimeType` | `subclass_of` |
| libedelib_dbus | `EdbusConnection` | `add_method_match`, `unregister_object` |
| libedelib_dbus | `EdbusMessage` | `clear_all`, `is_error_reply`, `is_method_call`, `is_signal` |
| libedelib_gui | `DirWatch` | `instance` |
| libedelib_gui | `IconLoader` | `clear_items`, `get_builtin_xpm_icon`, `get_fallback_icon`, `instance`, `repoll_icons`, `set_fallback_icon` |
| libedelib_gui | `MessageBox` | `clear_themed_icons`, `focus_button` |
| libedelib_gui | `Window` | `flush` |

## Used only by examples and tests (22)

| Library | Class | Functions |
|---|---|---|
| libedelib | `Config` | `exist`, `num_sections` |
| libedelib | `Db` | `exec_script`, `is_open`, `unset` |
| libedelib | `DesktopFile` | `set_not_show_in`, `set_only_show_in`, `try_exec`, `url` |
| libedelib | `File` | `getch`, `putch`, `readline` |
| libedelib | `Regex` | `split` |
| libedelib | `Resource` | `get_allocated` |
| libedelib_dbus | `EdbusConnection` | `setup_listener` |
| libedelib_dbus | `EdbusDict` | `key_type`, `remove`, `value_type_is_container` |
| libedelib_dbus | `EdbusList` | `remove`, `remove_all`, `value_type_is_container` |
| libedelib_dbus | `EdbusMessage` | `signature` |

## Classes nobody uses from outside

- `IconChooser` and `IconBox` (`libedelib_gui`): not used by any program. Only the examples of edelib use them.
- `ApplicationBootstrap` (`libedelib_gui`): no use outside edelib.
- `TimeZone` and `ConfigSection` (`libedelib`): used only inside edelib (the time zone data and the configuration reader).

## Part 2: what FLTK 1.4 and C++23 already cover

Question from Jose (2026-12-19): why so many functions? Answer: besides the GUI helpers, edelib does the work of Glib, GIO and libdbus. This part sorts the classes by what could replace them.

**Limits.** The FLTK 1.4 and C++23 equivalents come from knowledge of those APIs, **not checked against the patched FLTK headers** (there is no FLTK in the cloud session unless `tools/cloud/` is used). The usage counts are files of the other EDE components that contain the whole word, so they are upper bounds (`File`, `Window` and `Time` are common words). Done on the `claude/edelib-audit` branch, which still has the menu classes.

### 1. Covered by FLTK 1.4

| edelib | FLTK 1.4 | Note |
|---|---|---|
| `MenuBar`, `MenuButton`, `MenuItem`, `MenuBase` | `Fl_Menu_Bar`, `Fl_Menu_Button`, `Fl_Menu_Item` | Already done by `claude/menu-fltk14-migration`; the per-item tooltip is lost. |
| `MenuTooltip` | `Fl_Tooltip` | 0 uses outside edelib; goes with the migration. |
| `MessageBox` | `fl_message`, `fl_alert`, `fl_choice`, `fl_input` | Covers the basic cases; edelib adds themed icons and custom buttons. About 20 files use it. |
| `FontCache` | `Fl::set_fonts`, `Fl::get_font_name` | 2 uses. The `font_chooser` dialog has no FLTK equivalent. |
| `Window` | `Fl_Double_Window` | A wrapper that reloads EDE settings; about 23 files. |
| `Config` | `Fl_Preferences` | Different file format; 1 file uses it directly, and `DesktopFile` derives from it. |
| `IconChooser`, `IconBox` | `Fl_Native_File_Chooser` | Used only by edelib examples. |

### 2. Covered by C++23 (Linux and Wayland only)

| edelib | C++23 | Note |
|---|---|---|
| `Date`, `Time`, `DateTime`, `TimeZone` | `std::chrono` (calendar, time zones) | `TimeZone`: 0 uses outside edelib. |
| `Regex` | `std::regex` | 1 use. |
| `TempFile`, `Directory`, `FileTest`, directory helpers of `Util` | `std::filesystem` | 1 to 7 uses each. |
| `str_format`, `str_trim` (`StrUtil`) | `std::format`, `std::string` | `str_format`: 2 uses. |
| `Functional.h` | `std::ranges` | No use seen. |
| `Missing.c/h` (`setenv`, `strlcpy`, `scandir`, `daemon`) | modern glibc | Compatibility with old systems. Not counted: check with grep before removing. |
| `Color` (HTML conversion) | `fl_rgb_color` | 0 uses outside edelib. |

### 3. No equivalent (this is what edelib does instead of Glib, GIO and libdbus)

- freedesktop standards: `DesktopFile`, `MimeType`, `IconTheme`, `IconLoader`.
- desktop settings: `Db` (SQLite) and `Resource`.
- system: `DirWatch` (inotify), `SingleInstance`, `Run`.
- D-Bus: the `Edbus*` family.
- `ExpandableGroup` and `Xml` (a pugixml wrapper).

Removing everything in groups 1 and 2 would drop about 14 classes or files with no loss of function; groups 3 stays.

## Part 3: the tests of edelib

Question from Jose (2026-12-19): tests that nothing uses should be marked for removal; what do they test? The tests **are** used: `ctest` runs `edelib` (the `run_tests` executable), `edelib-db` (`run_db_tests`) and `version-arg` (`base/ede-core/CMakeLists.txt`). What goes is the test of a class that is removed. Matching of test file to class is by file name and includes; not run (no FLTK in the cloud session).

**Rule:** when a class or function is removed, its test is removed in the same commit.

| Test file | Tests | If the class goes |
|---|---|---|
| `conf`, `resource`, `desktopfile`, `mime`, `icontheme` | `Config`, `Resource`, `DesktopFile`, `MimeType`, `IconTheme` | Kept (part 2, group 3). |
| `db` (`run_db_tests`) | `Db` | Kept. |
| `dbus`, `dbus_roundtrip` | `Edbus*` | Kept. |
| `run`, `util` | `Run`, XDG paths of `Util` | Kept (the directory helpers of `util` follow `std::filesystem`). |
| `xml` | `Xml` | Kept. |
| `version_arg` | `--version` of the applications | Kept. |
| `labwc` | `LabwcSession` | Not audited. |
| `color` | `Color` | Candidate (0 uses outside edelib). |
| `datetime` | `Date`, `Time`, `DateTime` | Candidate (`std::chrono`). |
| `regex` | `Regex` | Candidate (`std::regex`). |
| `temp_file`, `directory`, `file_test`, `file` | `TempFile`, `Directory`, `FileTest`, `File` | Candidates (`std::filesystem`). |
| `strutil`, `string` | `StrUtil` (`string` seems to repeat it) | Candidates (`std::format`). |
| `functional`, `missing` | `Functional.h`, `Missing.h` | Candidates (`std::ranges`, glibc). |
| `utest`, `UnitTest`, `run_tests` | the own test framework | Kept while any test remains. |

Not wired into CMake: `test/perf/` (benchmarks; only `perf/asciidoc.html` is copied), `run-all.sh` and `abicheck.sh` (inherited scripts, not read in full). `test/xdg/icon-theme.cpp` is built but is not a `ctest` test.

## Part 4: external libraries that could replace edelib code

Question from Jose (2026-12-19): what in edelib can be replaced by external libraries that meet our requirements. Requirements assumed and confirmed by Jose: package in Debian sid, no Qt or GTK, compatible with C++23 and with the single FLTK event loop, compatible licence (LGPL accepted). Sources: web search of 2026-12-19; nothing was built or tried.

**Already external.** `Regex` wraps PCRE2, `Db` SQLite, `Xml` pugixml, `MimeType` the xdgmime copy in `src/xdgmime`, and the `Edbus*` classes sd-bus of libsystemd. Replacing those means replacing one wrapper with another.

| edelib (lines) | Candidate | Licence | What is known | Verdict |
|---|---|---|---|---|
| `Edbus*` (about 2000) | sdbus-c++ | LGPL-2.1 with an exception for header macros, templates and inline code | C++17, needs libsystemd (already a dependency), packaged in Debian | **Only clear replacement.** The API changes in the 5 files that use `Edbus`. Its documentation describes driving it from an external poll loop (`IConnection::getEventLoopPollData()` before each poll, then `processPendingEvent()` after each wake-up; two fds and a timeout), so no own thread is needed. Verified in the documentation only, not tried with FLTK (`Fl::add_fd`, `Fl::add_timeout`); see pending 8. |
| `DirWatch` (about 340) | efsw | MIT | inotify on Linux, no dependencies | Not worth it: edelib's own inotify code is 206 lines; whether efsw starts its own thread is not confirmed. |
| `DesktopFile` (414) | xdg-utils-cxx 1.0.1 | MIT | stdlib only, Desktop Entry 1.2 "mostly complete", Base Dir 0.7 draft, in Debian sid; 9 stars, 127 KB | Not now: not confirmed that it writes `.desktop` files, and `DesktopFile` does (10 files use it). |
| `IconTheme`, `IconLoader` (about 830) | XDGKit 1.0.0 | LGPL-2.1 | icon lookup by spec v0.13, returns paths and sizes, does not load images; 4 stars, 7 open issues, activity unknown | Not now: covers only the lookup half. |

Discarded: libqtxdg and mere-xdg need Qt; the other desktop-entry and icon libraries found are Rust or Go. GLib/GIO would cover desktop files and file monitoring but brings its own main loop; not researched.

Not searched: `Config`, `Resource`, `Run`, `SingleInstance`, `File`.

**Conclusion.** Part 2 (FLTK 1.4 and C++23) removes more code than any external library. From outside, only `Edbus*` to sdbus-c++ is worth studying.

## Pending

| # | Item | Kind |
|---|---|---|
| 1 | Decide which unused functions and classes are removed (Jose); remove them in one commit per class with the tests | D |
| 2 | Decide on the 22 used only by examples and tests: keep as API or remove with their examples | D |
| 3 | Repeat the audit with a symbol-level check (build every component and read the undefined symbols of each binary), which removes the name-match limit | I |
| 4 | Repeat after `claude/menu-fltk14-migration` is merged | I |
| 5 | Check the FLTK 1.4 and C++23 equivalents of part 2 against the patched FLTK headers, and grep the uses of `Missing.h` and `Functional.h` | I |
| 6 | Decide which classes of part 2, groups 1 and 2, are replaced and removed (Jose) | D |
| 7 | Decide on `test/perf/`, `run-all.sh`, `abicheck.sh` (unwired) and audit `LabwcSession` and its test | D |
| 8 | ~~Try sdbus-c++ driven from the FLTK loop~~ Done (2026-12-19, `edelib/SdbusFltk.h`): works for the notification server, the tray (watcher plus items), the battery applet and the shutdown and timedate callers; see part 5 | I |
| 9 | ~~Replace the `Edbus*` classes~~ Done on `claude/edelib-slim` with sdbus-c++ (see part 5) | I |
| 10 | Review `docs/edelib-usage.md` (who uses each function that stays, per component) and decide on the functions with no user outside edelib | D |

## Part 5: first slimming attempt (branch `claude/edelib-slim`, 2026-12-19)

Jose asked for an aggressive first attempt. What was done, in two commits on top of
`claude/menu-fltk14-migration`:

1. **Edbus replaced by sdbus-c++** (Debian sid package, LGPL-2.1 with header exception). The 7
   `Edbus*` classes (4,049 lines with the tests and `DBus.dox`) are gone. `edelib/SdbusFltk.h`
   (about 100 lines, header only) drives an sdbus connection from the FLTK loop. Ported:
   ede-shutdown, ede-timedate, ede-notify-daemon (server), ede-applet-battery-monitor and
   ede-applet-system-tray (watcher, items and dbusmenu; one connection instead of two).
   `EDELIB_HAVE_DBUS` and the no-D-Bus fallbacks were removed; sdbus-c++ is a hard requirement.
2. **Color, Regex, Functional and IconChooser removed** (with their tests and examples): Color →
   `fl_rgb_color()` / `Fl::get_color()`; Regex → `std::regex` (the PCRE2 dependency is gone);
   Functional and IconChooser had no real user.

Result (whole repository, `git diff --shortstat` against the base of the branch): 66 files
changed, 698 insertions, 7,189 deletions; inside `base/ede-core`, 6,356 lines fewer. Public
functions in the headers (raw count, see Method): 495 → 295. Exported symbols of the installed
libraries: 664 → 541, of which 238 → 170 are used by programs.

Checks: `ctest` 3/3 (edelib, edelib-db, version-arg); all 36 components that use edelib build with
the same warnings as before (ede-bug-tools 1, ede-files 1, ede-image-view 7, all pre-existing).
Tried on a private session bus under a headless compositor: all the notification methods
(`GetServerInformation`, `GetCapabilities`, `Notify` with replacement, `CloseNotification` with
the error for an unknown id); the tray watcher (properties, introspection, registering an item,
refresh on `NewIcon`, removal when the owner leaves the bus); the battery applet against a
simulated UPower, including `PropertiesChanged`. Not tried (needs input or a real system): clicks
and the item menu of the tray, `Activate`, and logind and timedated calls; they stay in the VM
tests of each `CLAUDE.md`.

Second round (same day): TempFile is gone (`Config::save()` uses `mkstemp()`; ede-crasher has a
70-line `TempFile.h` of its own). On the branch `claude/calendar-chrono`, which stacks on this one
and needs Jose's look at the calendar on screen, DateTime is gone too: ede-timedate has a small
`Date.h` on `std::chrono` (weekday, days per month and validity identical to `edelib::Date` for all
73,414 dates from 1900 to 2100; names come from the locale, so they need no translation of their
own). That also drops `Time` and `TimeZone`, which nobody used.

Left for later, by order of cost: MimeType (ede-files), the functions of group A (`DirWatch`,
`IconLoader::repoll`, `Window::single_buffer`), which touch overrides inside `Window.h`, and
FontCache plus FontChooser. These two go together (the chooser uses the cache inside) and only
ede-desktop-conf calls the chooser; FLTK 1.4 has no font chooser, so removing them means replacing
that dialog with a plain font list and size field. That is a visible change and Jose decides.
