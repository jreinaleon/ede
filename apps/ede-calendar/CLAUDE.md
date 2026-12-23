# ede-calendar

The calendar of EDE: a month, the events of a day and a dialog to write one. New (2026-12-22), catalogue no. 26.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))

## Build

`tools/build.sh ede-calendar` from the root of `ede`; tests with `--tests`.

## Specification

- `core/ics.{h,cpp}`: iCalendar (RFC 5545) with no window; `tests/test_ics.cpp`. Lines and components it does not interpret are kept and written back.
- One file of events: `calendar.file` in EDE's `Db` (menu File, Calendar file), by default `$XDG_DATA_HOME/ede/calendar.ics`. It is written atomically and read again when another program changes it (every 5 s); a file that cannot be read is never written.
- Repetition: daily, weekly (with BYDAY), monthly, yearly, with INTERVAL, COUNT, UNTIL and EXDATE. Other rules show only the first time and are kept ("Custom rule"). Deleting a repeating event asks: that day or all.
- Times with a zone or in UTC are shown in local time; an edited event is written as local ("floating") time.
- The week starts on the day of the locale; 12/24 hours follow `clock.format`. Dates are typed as YYYY-MM-DD and times as HH:MM.
- `ede-calendar FILE.ics` and File, Import merge the events of a file by UID, after asking.

## Pending

- No reminders or notifications (they need something running with the window closed).
- No CalDAV or other synchronisation. Editing a repeating event changes the whole series.
- The panel clock does not open it (catalogue no. 26).
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-22): month view, events of a day, new event saved to the file.
- ⬜ On the real screen: menus, keys (arrows, Page Up/Down), double click on a day, edit and delete, import.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
