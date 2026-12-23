# ede-mixer

The audio mixer of EDE (catalogue no. 7): outputs, inputs and the volume of each program. A front end of `pactl`, so it works with PulseAudio and with PipeWire (`pipewire-pulse`). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- `pactl` at run time (Debian `pulseaudio-utils`) and a sound server; without them the window says so

## Build

`tools/build.sh ede-mixer` from the root of `ede`; tests with `--tests`.

## Specification

- Tabs: Outputs, Inputs, Playback (programs playing), Recording (programs recording).
- Each device: volume, mute, default, and its port when it has more than one. Each program: volume, mute, and the device it uses when there is more than one.
- Volumes go from 0 to 100 %. A louder one set elsewhere is shown with its number and is only changed when the slider is moved. The balance between channels is kept.
- Inputs hide the monitors of the outputs (unless one is the default input).
- `core/pactl.{h,cpp}`: pactl run with no shell, in English (`LC_ALL=C.UTF-8`, the output is parsed) and with a time limit of 2 s. The text output is read, not `--format=json`: pactl up to 17.0 does not write non-ASCII names correctly in JSON.
- `pactl subscribe` tells of changes made elsewhere. `client` events are ignored: every run of pactl makes one.
- Without a server it says so and tries again every 3 s.
- Single instance. In the Settings menu (`X-EDE-Settings`), and the mixer the volume applet opens.

## Pending

- No card profiles (stereo, surround, HDMI) and no level meters.
- No manual in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-23): against PulseAudio with null devices: slider, mute, default, moving a program to another output, a change made elsewhere, server stopped and started again; against pipewire-pulse: the lists. Choosing a port was not tried (null devices have none).
- ⬜ Real screen with sound (pending-tests 5.18).

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
