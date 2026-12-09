# FLTK patches

EDE needs features that FLTK 1.4 does not have yet. `tools/build-ede.sh` clones
FLTK (`FLTK_TAG`, default `release-1.4.3`), applies these patches in order with
`git am`, builds it for Wayland only (`tools/build-fltk.sh`) and installs it in the
EDE prefix. EDE does not build with an unpatched FLTK.

| Patch | Why |
|---|---|
| `0001-Wayland-support-zwlr_layer_shell_v1-windows.patch` | Panel, desktop and notifications as layer-shell surfaces (anchored, exclusive zone). New API in `FL/wayland.H`: `fl_wl_layer_shell_available()`, `fl_wl_layer_window()`, `fl_wl_layer_set_exclusive_zone()`, `fl_wl_layer_set_margin()`. |
| `0002-Wayland-close-the-menus-of-layer-surfaces-on-a-click.patch` | Menus of a layer surface (the start menu of the panel) close when the user clicks outside them, also on another client such as the desktop: explicit popup grab, and the menu loop ends when the compositor dismisses the menu. |
| `0003-Wayland-tooltips-do-not-take-pointer-input.patch` | Tooltips get an empty input region, so a click or a mouse wheel turn over the widget below the tooltip reaches the widget (e.g. the wheel over the volume applet while its tooltip is shown). |

Patches 0001 and 0002 were proposed upstream on fltk.coredev (December 2026), rebased onto
FLTK `master` (future 1.5) in the `wayland-layer-shell` branch of
https://github.com/jreinaleon/fltk. FLTK 1.4 only takes bug fixes, so new features can only
land in 1.5.
