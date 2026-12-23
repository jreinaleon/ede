# ede-paint

Paint program in the style of the one in Windows 98: toolbox on the left, picture in the middle, palette and status line below. Written for EDE Desktop 3.0 (2026-12-22), not ported from the original EDE.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules: find_package(ede-core); `edelib/ImageOps.h` for rotate, flip, crop and loading any image as RGB)

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work-v2/install`, in the package `/opt/ede`). It needs the version of ede-core that has `ImageOps.h`.

## Specification

- One source file, `ede-paint.cpp`. The picture is an RGB buffer (`Canvas::px`); the canvas widget draws only the visible part, scaled with nearest-neighbour for the zoom (1 to 8, magnifier tool or View menu).
- Tools: select (rectangle), eraser, fill, colour picker, magnifier, pencil, brush, airbrush, line, rectangle, ellipse, rounded rectangle. Left button draws with the foreground colour, right button with the background colour (also in the palette: left click sets the foreground, right click the background). Shift keeps a line at multiples of 45 degrees and makes shapes square or round. Size (5 steps: line thickness, brush, eraser and airbrush size) and fill style (outline, outline and fill, fill) are the two boxes under the tools.
- Shapes are polygons: the outline is stamped along the points with the line thickness, the fill is an even-odd scanline fill sampled at pixel centres; the preview while dragging restores a copy of the picture and draws again.
- Edit: undo and redo (30 steps, a snapshot of the whole picture each), select all, clear selection, crop to selection. Image: flip, rotate 90/180, invert colours, canvas size (what fits is kept, the new area is the background colour), clear image.
- Files: open any format FLTK reads (alpha is composed on white); save PNG or BMP (24 bit, written here), chosen by the extension. A changed picture is marked with `*` in the title and the program asks before it is lost.
- Limits that are only safeguards: pictures up to 8192 x 8192, 30 undo steps.

## Pending

- Not from the original program yet: text, curve, polygon and free-form select tools; moving or copying a selection; clipboard; zoom by a drag of the magnifier; the "Attributes" dialog with units; transparent selection.
- Icons for the tools are drawn with FLTK primitives (`draw_glyph`): look at them on the real screen and decide whether they need artwork.
- Translations: `locale/es.po` (Spanish), installed with `ede_translations()`.
- A menu entry icon: the `.desktop` file uses the generic `applications-graphics`.
- CI workflow (`.github/workflows/ci.yml`) and its own GitHub repository `ede-paint` are not created yet (Jose).

## Tests in the VM

- Checked headless on `ede-compositor` with `vinput` (2026-12-22): pencil, line, rectangle, ellipse and rounded rectangle with the three fill styles, fill, brush, airbrush, magnifier (zoom 2), selection, undo, rotate right, Save of an opened PNG (the file has the pixels drawn).
- ⬜ On the real screen: every tool and its look next to the original program, the palette, Save as with the file chooser (PNG and BMP), Open, canvas size, crop, the question when leaving with changes.
- ⬜ The Ctrl shortcuts (`vinput` sends no modifiers).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
