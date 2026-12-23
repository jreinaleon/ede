# ede-screenshot

The screenshot tool and screen recorder of EDE: the whole screen, one window or a region, after a
delay; a picture is saved or copied to the clipboard, a video is saved (catalogue no. 9 and 33).
New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `grim` (takes the picture), `slurp` (chooses a window or a region), `wl-copy`
  of `wl-clipboard` (clipboard), `wf-recorder` (video; `pactl` and PulseAudio or pipewire-pulse
  for its sound). Without one of them what needs it is off and says why.

## Build

`tools/build.sh ede-screenshot` from the root of `ede`; tests with `--tests`.

## Specification

- A front end: the picture is taken by `grim` into a temporary PNG in `$XDG_RUNTIME_DIR`, shown
  in the window, then saved (default: the user's pictures folder, `Screenshot_DATE_TIME.png`) or
  copied with `wl-copy`. Programs are run without a shell and never block the window
  (`edelib/Child.h` of ede-core; the rest is in `core/capture.{h,cpp}`, both tested by
  `tests/test_capture.cpp`).
- The window hides while the picture is taken. Order: choose (window or region), wait the delay,
  take, so the delay can be used to open a menu inside the chosen area.
- A window is chosen with `slurp -r` among the rectangles that `ede-compositor` answers to its
  IPC command `windows`; on another compositor that choice is off. The picture is what the
  screen shows in that rectangle, so a window on top of the chosen one is in it.
- `--screen`, `--window`, `--region` take the picture at once (for key bindings); `--delay N`.
- Key bindings (ede-core `data/defaults.sql`): Print the screen, Shift+Print a region,
  Ctrl+Print a window.
- The compositor has to offer `wlr-screencopy`; if it does not, the window says what grim says.

## Recording

- "Record video" (or `--record`, key Ctrl+Shift+Print) runs `wf-recorder` over the same three
  choices and delay. The window then minimizes to the panel; restore it and press "Stop
  recording", close it, or press Ctrl+Shift+Print again. The video goes straight to the user's
  videos folder, `Recording_DATE_TIME.mp4`.
- One recording at a time: `$XDG_RUNTIME_DIR/ede-screenshot-record.lock` holds the process id
  of the one recording; a second `--record` sends it SIGUSR1. SIGINT, SIGTERM and SIGHUP end
  the recording (the file is finished first) and the program (`core/record.{h,cpp}`).
- wf-recorder is stopped with SIGINT so that it closes the file (killed after 30 s).
- Sound: none (default), of the computer (the monitor of the default output, asked to `pactl`)
  or the microphone (the default source).
- With several screens "whole screen" records one, chosen with `slurp -o`: a video cannot span
  screens, nor can a window or region that lies across two.
- A window is recorded as the rectangle it had when chosen: it does not follow it. Sizes are
  rounded down to even numbers, as the video format (H.264, yuv420p) needs.
- The pointer is always in the video ("Include the pointer" is only for pictures).

## Pending

- In a picture one screen cannot be chosen by name: "whole screen" is all of them together.
- The copied picture is PNG only.
- While recording, nothing in the panel says so beyond the minimized window.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ On the real screen: the three choices, the delay with a menu open, the Print keys, copy
  and paste into another program, save.
- ⬜ Recording on the real screen: the three choices, stop from the window and with
  Ctrl+Shift+Print, the video plays in ede-player, the sound of the computer and the microphone.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
