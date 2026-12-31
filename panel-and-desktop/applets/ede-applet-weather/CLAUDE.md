# ede-applet-weather

The weather of one place in the panel: icon and temperature; a click opens a popup with the current conditions and four days. `ede-weather` chooses the place and the units.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

- With the panel at the top the popup opens below it (`applet_popup_y()` of the panel SDK, 2026-12-31).

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))
- ede-panel installed, for its SDK (find_package(ede-panel-sdk))
- nlohmann-json3-dev to build; at run time `curl`

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
ctest --test-dir build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- Files: `Forecast.{h,cpp}` (settings, curl command lines, reading of the answers; no FLTK, `tests/forecast_test.cpp`), `Weather.cpp` (applet and popup), `ede-weather.cpp` (dialog, "Weather" in Settings).
- Source: Open-Meteo (free for non-commercial use, under 10,000 calls a day; CC BY 4.0, so the popup names it). No key and no account.
- **Privacy:** nothing is sent until the user chooses a place; then its coordinates every refresh, and in the dialog the name searched. No location by IP or GeoClue.
- Database keys: `weather.forecast_url`, `weather.search_url`, `weather.refresh_minutes` (30, never under 10) in `defaults.sql`; `weather.place`, `weather.latitude`, `weather.longitude`, `weather.units` (`celsius`, `fahrenheit`, unset: the locale) written by the dialog, which then calls the foreign callback `ede-weather-changed`.
- `curl` runs without a shell (`edelib/Child.h`), only over https, at most 20 s and 60 kB, and is polled from the FLTK loop. After a failure it asks again in 5 minutes; data older than 3 hours are not shown.
- No `curl`: the applet hides. No place: a click opens the dialog.
- The dialog's texts are in the gettext domain of the applet (`ede-applet-weather`).
- A user database with its own `panel.applets` needs `weather` added.

## How to test

- A fake `curl` in the `PATH` of the panel that prints a saved answer (the last argument is the URL: `*geocoding*` for the search).

## Tests

- ✅ Cloud, 2026-12-23: unit test, headless sway with a fake `curl`, and the place search against the real service. The real forecast answered 429 (daily limit of the shared address).
- ⬜ Real screen and real forecast: test 6.43 of `docs/pending-tests.md`.

## Keyboard and screen readers

- The applet takes the keyboard focus; Enter or Space open the popup, Escape closes it. The dialog is ordinary widgets. Not tried with Orca.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
- Off by default since 2026-12-23: it is switched on in `ede-panel-conf`.
