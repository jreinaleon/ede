# ede-camera

The camera program of EDE: photos and videos with the computer's camera (catalogue no. 41).
New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- libjpeg
- at run time: `ffmpeg` (videos only; without it photos work and the window says what is
  missing); `xdg-utils` or ede-launch to open what was taken. Sound is taken from the default
  PulseAudio source (PipeWire's included).

## Build

`tools/build.sh ede-camera` from the root of `ede`; tests with `--tests`.

## Specification

- The cameras are the `/dev/video*` nodes that take pictures (metadata nodes are left out).
  Formats read: RGB24, BGR24, YUYV, UYVY, NV12, YUV420, MJPEG and grey. One entry per size, the
  fastest format of each; it starts with the largest up to 1280x720.
- The view is mirrored by default; photos and videos are never mirrored.
- "Take photo" (space bar), with an optional self-timer of 3 or 10 s. Saved as JPEG in
  `<pictures>/Camera/Photo_<date>.jpg` (the folder's name is translated), never over a file.
- "Record video" (Ctrl+R): the raw pictures are piped to `ffmpeg` (H.264, AAC if "Record
  sound" is on) into `<videos>/Camera/Video_<date>.mp4`, timed as they arrive. If ffmpeg falls
  behind, pictures are dropped. Closing while recording saves the video first. "Stop" closes
  the pipe; ffmpeg is interrupted after 5 s and killed after 15 s.
- Without a camera, with one in use, without permission (group `video`) or when it is
  unplugged, the window says so and looks again every 2 s.
- One instance.
- What needs no window is in `core/` (`camera.{h,cpp}`: V4L2 and decoding;
  `record.{h,cpp}`: the files and ffmpeg), tested by `tests/test_camera.cpp` with a made-up
  camera (`tests/fake_camera.cpp`, preloaded; the program can be tried with it too:
  `LD_PRELOAD=build/libfake_camera.so FAKE_CAMERA=/dev/video9`, an empty file there).

## Pending

- Cameras that only work through libcamera (some recent laptops, Intel IPU6) are not seen:
  V4L2 only.
- No brightness, zoom or focus controls, no gallery, choices are not remembered.
- A large MJPEG picture is decoded in the window's loop.
- The icon (`camera-web`) is not in EDE's own icon theme.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ With a real camera: the list and sizes, the picture moves smoothly, a photo, the
  self-timer, a video with sound that plays with picture and sound together, unplug and plug
  again, another program using the camera.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
