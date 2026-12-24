# ede-image-view

Image viewer with a few edits: rotate (left, right, 180), flip (horizontal, vertical), crop to a selection, undo, save.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core))

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- The viewer keeps one working picture (`pic`, an `Fl_RGB_Image` copy of the file's pixels) and a scaled copy of it for the zoom (`shown`). Edits go through `edelib/ImageOps.h` (`image_rotate90/180`, `image_flip`, `image_crop`; tested in `ede-core/test/imageops.cpp`) and each one pushes the previous picture on an undo stack. Zoom only rescales; it no longer reloads the file (which would have thrown the edits away).
- Crop: drag with the left button over the picture (dashed rectangle), then "Crop to selection" in the right-click menu. Without a selection it explains how.
- Save writes PNG, the only format FLTK writes (`fl_write_png`): a file that is not a PNG is saved as a new `.png` through "Save as". Changes are marked with `*` in the title; open, previous/next, exit and the window close button ask before dropping them.
- Toolbar (`edelib/ToolBar.h`, 2026-12-24) with the actions of the right-click menu; hidden in fullscreen (leave it with F11 or the menu). The window is never narrower than the toolbar.
- Not done: arbitrary-angle rotation, resize, a crop handle that can be adjusted after the drag, saving as JPEG.

## Pending

- -Wformat-truncation warnings.
- Modern formats (WebP) if FLTK supports them.

## Tests in the VM

- ⬜ Open PNG, JPG, SVG.
- Checked headless (2026-12-22, `ede-compositor` + `vinput`): rotate right, selection drawn, crop and Save of a PNG: the file has the size of the selection and the expected colour.
- Checked headless (2026-12-24, sway + `vinput`): from the toolbar, rotate, undo, zoom out and in, original size, fullscreen and F11 back; Spanish tooltips.
- ⬜ On the real screen: every button of the toolbar, every item of the right-click menu, Undo, Save as with the file chooser, the question when leaving with changes, the Ctrl shortcuts (not testable with `vinput`: it sends no modifiers).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
