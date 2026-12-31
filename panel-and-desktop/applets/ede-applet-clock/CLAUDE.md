# ede-applet-clock

Clock; a click opens a calendar popup above the panel.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

- With the panel at the top the popup opens below it (`applet_popup_y()` of the panel SDK, 2026-12-31).

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- ede-timedate, ede-calendar, ede-alarms (only started from the popup; without ede-calendar or ede-alarms its button is not shown)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- 12 or 24 hours from the database key `clock.format` (set by ede-timedate), else from the locale (`edelib/ClockFormat.h`); the foreign callback `ede-clock-format` makes it read the key again. The width fits the longest time of the format and the panel lays the applets out again when it changes.
- Tooltip: the full date in the user's language (`LC_TIME`, set by `EDE_APPLICATION`).

## Calendar popup (2026-12-23)

- `CalendarPopup.{h,cpp}`: today's full date, a month of six weeks (the first day of the week of the locale, `edelib/Week.h`), today highlighted, the days of the other months in grey. `MonthGrid.h` has the date arithmetic (`tests/month_grid_test.cpp`).
- `<`, `>` and the wheel change the month; a grey day shows its month; the month's title goes back to today. Keys: Left/Right or Page Up/Down (month), Up/Down (year), Home (today), Escape.
- "Calendar" starts `ede-calendar`, "Date and time" starts `ede-timedate`, "Alarms and timers" (a row of its own) starts `ede-alarms`. A click outside or on the clock closes it.
- A tooltip-kind xdg popup of the panel, as the brightness popup.
- Not done: the days with events are not marked (the iCalendar reader is inside `apps/ede-calendar`).

## Tests in the VM

- ✅ Clock and shading on mouse over.
- ✅ Headless, `ede-sid` (2026-12-20): es_ES shows 14:14:32; after saving `12` it changed at once to "02:14:35 p. m." with a wider box, and back with `24`.
- ✅ Real screen: change the format in ede-timedate and see the panel follow.

- ✅ Headless sway, cloud, Ubuntu 24.04 (2026-12-23), es_ES and en_US: open, change month (buttons, wheel, Left), grey day, back to today, Escape, click outside, both buttons.
- ⬜ Real screen (`ede-compositor`): test 6.32 of `docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Keyboard and screen readers (2026-12-23)

- Takes the keyboard focus; Enter or Space open the popup. The days and buttons of the popup are labelled widgets; not tried with Orca.
