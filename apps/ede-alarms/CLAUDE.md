# ede-alarms

Alarms at a time of day and countdown timers (catalogue no. 36). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `paplay` (pulseaudio-utils) or `pw-play`, and the sound of
  `sound-theme-freedesktop`. Without them the window that rings says so and beeps.

## Build

`tools/build.sh ede-alarms` from the root of `ede`; tests with `--tests`.

## Specification

- One program, three uses: the window; `--watch`, the background program the session starts
  (the window starts it too if it is not running; one per Wayland display); `--ring`, started by
  `--watch` for each thing that is due, a window with its sound.
- Alarms: hour and minute, text, the days of the week to repeat on (none: only once), on and
  off. Snooze for a number of minutes set in the window.
- Timers: hours, minutes and seconds and a text; start, pause, reset. They are kept, so one can
  be started again. They run without the window.
- The ringing window has "Stop" and "Snooze" (alarm) or "Start again" (timer). The sound
  repeats until the window is closed, ten minutes at most.
- Due more than ten minutes ago (the computer was off or asleep): the window says it was
  missed, with no sound.
- 12 or 24 hours as the panel clock (`clock.format`).
- Everything is in `$XDG_CONFIG_HOME/ede-alarms/alarms`, one line per item, changed under a
  lock. What needs no window is in `core/alarms.{h,cpp}`, tested by `tests/test_alarms.cpp`.
- `--watch` sleeps on a timer of the real clock (never more than a minute, to follow the time
  zone) and ends when its connection to the compositor does.

## Tried

- Cloud, Ubuntu 24.04, headless sway (2026-12-23): add an alarm and a timer, both ring with the
  window closed (a PulseAudio stream on a silent device), snooze, missed alarm, the button of the
  clock popup, `--watch` ends with the compositor.

## Pending

- It does not wake a sleeping computer, and nothing rings without a session.
- With the screen locked the sound plays; the window is seen after unlocking.
- The ringing window is an ordinary window: a full-screen program can cover it.
- No stopwatch or world clock. No choice of sound.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ On the real screen, with sound: an alarm and a timer with the window closed, snooze, stop,
  a repeating alarm, after suspending, after logging in again.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
