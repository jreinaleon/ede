# FLTK patches

EDE needs features that FLTK 1.4 does not have yet. `tools/build-ede.sh` clones
FLTK (`FLTK_TAG`, default `release-1.4.3`), applies these patches with `git am`
and installs it in the EDE prefix (use `--system-fltk` to skip it).

| Patch | Why |
|---|---|
| `0001-Wayland-support-zwlr_layer_shell_v1-windows.patch` | Panel and desktop as layer-shell surfaces (anchored, exclusive zone) under Wayland. New API in `FL/wayland.H`: `fl_wl_layer_shell_available()`, `fl_wl_layer_window()`, `fl_wl_layer_set_exclusive_zone()`, `fl_wl_layer_set_margin()`. Intended to be proposed upstream. |

Programs must keep building with an unpatched FLTK: check for the API with
`FL_WL_LAYER_TOP` (an enum, so test it in CMake with `check_cxx_source_compiles`)
and fall back to labwc window rules when it is missing.
