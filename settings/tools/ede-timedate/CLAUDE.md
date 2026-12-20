# ede-timedate

Date, time, zone and NTP through org.freedesktop.timedate1.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- sdbus-c++ ≥ 2.0 (Debian sid package), through `ede::edelib_dbus`; D-Bus is driven from the FLTK loop with `edelib::SdbusFltk` (no thread)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- SetTimezone, SetTime (µs, absolute, interactive), SetNTP(true); errors with the text of timedated.
- Locale: `EDE_APPLICATION` sets `LC_TIME` from the environment, so month and day names and the first day of the week (`Date::first_weekday()`, from glibc's `week-1stday` and `first_weekday`: Monday in es_ES, Sunday in en_US and C) are the user's. The weekday headers are the first two UTF-8 characters of each name (the accented letter of the Spanish Saturday stays whole, not a cut byte).
- Time format: the menu writes the database key `clock.format` (`12` or `24`) on Apply and calls the foreign callback `ede-clock-format`, so the panel clock changes at once (`edelib/ClockFormat.h`). Without the user's value the locale decides (24 h in es_ES, 12 h in en_US). The time box shows the choice at once (12 h with the locale's a.m./p.m.: "02:13:52 p. m." in es_ES); `hour()` always counts 0-23.

## Pending

- The texts of the window are not translated yet (no Spanish catalogue).

## How to test

- Private system bus with a simulated timedated.

## Tests in the VM

- ⬜ Change time and zone (polkit; the agent may be missing).
- ✅ Headless, `ede-sid` (2026-12-20): es_ES shows "diciembre, 2026" and the week from Monday (lu … do, Sunday column tinted); `LANG=C` shows Sunday first in English; 12 h shows "02:13:52 p. m." and fits the box.
- ⬜ Calendar on screen: the right weekday for today, month names, arrow keys across month and year ends, tooltip with the distance in days or months. `Date.h` (std::chrono) gave the same weekday, days per month and validity as the old `edelib::Date` for every date from 1900 to 2100 (73,414 dates). The title buffer holds the longest month name `Date::month_name()` can return (63 bytes), so the build has no `-Wformat-truncation` warning.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
