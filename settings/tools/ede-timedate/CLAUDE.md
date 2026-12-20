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

## Pending

- 12/24 h format that the clock of the panel uses.

## How to test

- Private system bus with a simulated timedated.

## Tests in the VM

- ⬜ Change time and zone (polkit; the agent may be missing).
- ⬜ Calendar on screen: Sunday first, the right weekday for today, month names, arrow keys across month and year ends, tooltip with the distance in days or months. `Date.h` (std::chrono) gave the same weekday, days per month and validity as the old `edelib::Date` for every date from 1900 to 2100 (73,414 dates). The title buffer holds the longest month name `Date::month_name()` can return (63 bytes), so the build has no `-Wformat-truncation` warning.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
