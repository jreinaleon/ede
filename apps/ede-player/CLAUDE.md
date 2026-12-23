# ede-player

The video player of EDE: the control window of mpv (catalogue no. 14). New (2026-12-22).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)), nlohmann-json
- mpv at run time (Debian `mpv`); without it the window says so

## Build

`tools/build.sh ede-player` from the root of `ede`; tests with `--tests`.

## Specification

- mpv shows the picture in a window of its own (a Wayland window cannot be placed inside another program's) and ede-player holds the list and the controls, talking to it through its JSON IPC (`core/mpv.{h,cpp}`, tested with a real mpv by `tests/test_mpv.cpp`).
- mpv is started when the first file is opened, ends with ede-player (also if it dies) and is started again if its window was closed. It keeps reading the user's `mpv.conf`, where its own options belong.
- Open, add, open an address, load subtitles, drag and drop; play, pause, stop, previous, next, seek (arrows, 10 s), speed, full screen, audio and subtitle tracks, mute, volume (`player.volume` in EDE's `Db`).

## Pending

- Two windows: to have one, the picture would have to be drawn by the program itself (libmpv and software rendering), at a cost in CPU. To be decided after trying it.
- Video files are not remembered (recent files, position).
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-22, no sound output): two videos opened from the command line, pause, seek.
- ⬜ On the real screen: the two windows together on `ede-compositor`, sound, full screen, subtitles, drag and drop, closing the mpv window and opening again.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
