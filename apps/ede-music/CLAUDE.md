# ede-music

The music player of EDE: library, queue and playlists. A front end of mpd (catalogue no. 15), which does the playing, so the music goes on when the window is closed. New (2026-12-22).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- mpd at run time (Debian `mpd`); without it the window says so

## Build

`tools/build.sh ede-music` from the root of `ede`; tests with `--tests`.

## Specification

- `core/mpd.{h,cpp}`: the MPD protocol with a time limit on every call. `core/server.{h,cpp}`: the user's own mpd. `tests/test_mpd.cpp` runs a real one (skipped without mpd).
- Server: `music.server` in EDE's `Db` (socket path or host:port). Empty: `$MPD_HOST`, then the own server or one of the user's (`$XDG_RUNTIME_DIR/mpd/socket`), and else an own one is started with its configuration and state in `$XDG_DATA_HOME/ede/music/`. The system-wide mpd of a distribution is deliberately not used unless set.
- Music folder of the own server: `music.folder` (empty: `XDG_MUSIC_DIR`, else `~/Music`). The password of a server is not stored.
- Library by folders with a search box, queue, playlists (save, load, add, delete), play, pause, stop, previous, next, seek, volume, random, repeat.

## Pending

- No album art, no browsing by artist or album, no reordering of the queue.
- The volume is the one of mpd's software mixer.
- The state is polled every 500 ms.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-22, against a test mpd with no sound output): library, add a folder, play now, queue.
- ⬜ On the real screen, with sound: the own server starts by itself and finds `~/Music` (or the folder `XDG_MUSIC_DIR` names in Spanish), sound through PipeWire, playlists, search, settings.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
