# ede-colorpicker

The colour picker of EDE: the colour of any point of the screen as HEX, RGB, HSL and HSV
(catalogue no. 34). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `grim` (reads the pixels) and `slurp` (chooses the point). Without one of them
  picking is off and says why; writing, adjusting and copying colours still work.

## Build

`tools/build.sh ede-colorpicker` from the root of `ede`; tests with `--tests`.

## Specification

- "Pick a colour": the window hides, `grim` takes all the screens into two temporary PPM files
  in `$XDG_RUNTIME_DIR` (at their own scale, and at scale 1 to know it), then `slurp -p` asks for
  a point (with no dimming) and the 15x15 pixels around it are read from the first file. The
  screen is taken first because a pointer drawn in software (virtual machines) is part of the
  picture and would be on top of the chosen point. So what changes on the screen while choosing
  is not seen. Programs are run without a shell and never block the window (`edelib/Child.h`).
- The layout of the screens has to start at 0,0, as `ede-display-conf` and the compositor's
  automatic layout leave it.
- A magnifier shows those pixels; a click or the arrows choose another one.
- HEX can be typed (`#f80`, `#ff8800`, `255,136,0`, `rgb(...)`; Enter). "Adjust..." is FLTK's
  colour chooser. Each format has its "Copy" button; Ctrl+C copies the HEX.
- The last 16 colours picked, typed, adjusted or copied are kept in
  `$XDG_STATE_HOME/ede-colorpicker/recent` (else `~/.local/state`).
- `--pick` asks for the point at once (for a key binding; none is set).
- What needs no window is in `core/color.{h,cpp}`, tested by `tests/test_color.cpp`.
- The compositor has to offer `wlr-screencopy`.

## Pending

- No magnifier while choosing the point on the screen: it is corrected afterwards in the window.
- With a software pointer, choosing exactly where the pointer was when the screen was taken
  gives the pointer's colour.
- Colours are read as the screen shows them; no colour profiles.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ On the real screen: pick (also on a scaled screen and on a second screen), the magnifier,
  cancel with Escape, copy and paste into another program, the recent colours after reopening.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
