# FLTK patches

EDE needs features that FLTK 1.4 does not have yet. `build-fltk.sh` (in this
repository; `tools/build-all.sh` of the `ede` repository calls it) clones
FLTK (`FLTK_TAG`, default `release-1.4.3`), applies these patches in order with
`git am`, builds it for Wayland only and installs it in the EDE prefix.
EDE does not build with an unpatched FLTK.

| Patch | Why |
|---|---|
| `0001-Wayland-support-zwlr_layer_shell_v1-windows.patch` | Panel, desktop and notifications as layer-shell surfaces (anchored, exclusive zone). New API in `FL/wayland.H`: `fl_wl_layer_shell_available()`, `fl_wl_layer_window()`, `fl_wl_layer_set_exclusive_zone()`, `fl_wl_layer_set_margin()`. |
| `0002-Wayland-close-the-menus-of-layer-surfaces-on-a-click.patch` | Menus of a layer surface (the start menu of the panel) close when the user clicks outside them, also on another client such as the desktop: explicit popup grab, and the menu loop ends when the compositor dismisses the menu. |
| `0003-Wayland-tooltips-do-not-take-pointer-input.patch` | Tooltips get an empty input region, so a click or a mouse wheel turn over the widget below the tooltip reaches the widget (e.g. the wheel over the volume applet while its tooltip is shown). |
| `0005-Wayland-give-a-button-event-the-coordinates-of-the-p.patch` | A click after a menu of a layer surface was closed by the compositor (labwc 0.8 closes it with `popup_done` on a click outside and does not send that click) got the coordinates of the click that had opened the menu, so the menu opened again in its old place. Button events now take the pointer's current coordinates. Fixes the 0002 case. |
| `0004-Wayland-initialize-the-seat-s-pointer_outputs-list-w.patch` | Every FLTK program crashed at startup on a compositor that announces `wl_data_device_manager` but no `wl_seat` (weston with its headless backend): the seat was allocated without initializing its `pointer_outputs` list. Needed to test EDE on a compositor without layer-shell. |
| `0006-Wayland-keep-the-windows-of-a-screen-that-is-removed.patch` | FLTK deleted every window that was on a screen when the compositor removed it, so an application exited when its only screen went away. wlroots 0.19 and later remove the outputs while the user is on another console, so every FLTK application disappeared after a console switch. The windows now stay and forget the screen (also freed from their lists: see the table below). Same idea as FLTK master's 6b9fb46b, plus the list clean-up it lacks. |
| `0010-Accessibility-publish-the-widgets-to-screen-readers.patch` | FLTK published nothing to screen readers. With `FLTK_OPTION_ACCESSKIT` every FLTK program is read and driven through AT-SPI (AccessKit, `accesskit-c`): see `accessibility/README.md` of the patched tree. |
| `0011-Wayland-count-latched-and-locked-modifiers-and-repor.patch` | `Fl::event_state()` only had the modifiers physically held, so with sticky keys Ctrl+C did nothing, and `FL_META` (the Super key) was never set. |
| `0012-Fl_Return_Button-don-t-draw-the-return-arrow.patch` | "OK" and similar buttons showed their icon and, at the right, FLTK's return arrow. Enter works as before. |
| `0013-Wayland-a-program-can-draw-the-drag-and-drop-icon.patch` | Dragged files showed nothing under the pointer. New `fl_wl_dnd_icon()` in `FL/wayland.H`; `ede-files` draws the icon and the name. |
| `0014-Fl_Native_File_Chooser-keep-the-folder-when-the-pres.patch` | "Save as" for a new document (`epad` and others that set an empty name) listed the file systems instead of the folder, with OK inactive. |

## Upstream status

FLTK 1.4 (`branch-1.4`) only takes bug fixes; new features go to `master` (future 1.5).
Branches rebased onto FLTK `master` live in the fork https://github.com/jreinaleon/fltk.
Keep this table up to date: a patch leaves `patches/` once FLTK ships it.

| Patch | Kind | Fork branch (on `master`) | Status |
|---|---|---|---|
| 0001 layer-shell windows | feature (1.5) | `wayland-layer-shell` | Proposed as an RFC on fltk.coredev (2026-12-09); the fork and branch were posted on request. Under review by Manolo: the single-file branch `claude/layer-shell-single-file` was sent on 2026-12-22; his two proposals are in `claude/layer-shell-own-registry` and `claude/layer-shell-window-driver` (2026-12-31, not sent; EDE's patches unchanged), replayed on the current `master` in `claude/layer-shell-own-registry-master` and `claude/layer-shell-window-driver-master`; the latter passed Jose's 9 checks of the test program on the VM (2026-12-31). No pull request until the review ends. |
| 0002 close menus of layer surfaces | feature (1.5), needs 0001 | `wayland-layer-shell` | Same as 0001. |
| 0003 tooltips without pointer input | bug fix (1.4 and 1.5) | `wayland-tooltip-input` | Not proposed yet. To do first: a small standalone program that shows the bug (the tooltip must be placed under the pointer, e.g. moved up by the compositor at the bottom edge of the screen; EDE shows it with the bottom panel). Propose it separately from the layer-shell RFC. |
| 0005 button coordinates | fix for 0002 (1.5) | `wayland-layer-shell` (`c4f3e05`) | Added to the branch already posted, as a new commit. Found in the VM with the test program (background menu reopened in its old place). |
| 0004 seat without wl_seat | bug fix (1.4 and 1.5) | `wayland-seat-init` | Not proposed yet. Reproduce with any FLTK program on `weston --backend=headless`. The 1.4.3 patch and the `master` branch differ only in context. |
| 0006 keep windows on screen removal | bug fix (1.4 and 1.5) | none yet (the patch is against 1.4.3) | Not sent. FLTK master dropped the deletion in 6b9fb46b (2025-03-16) but keeps a use-after-free with compositors that send no `wl_surface.leave` (wlroots); the commits do not cherry-pick onto 1.4.3. The request to fltk.coredev (fix in master, port to branch-1.4) is drafted in `upstream/output-removal-branch-1.4.md`; Jose sends it after the real-screen test. |
| 0007 Up in a menu with nothing selected | bug fix (1.4 and 1.5) | none yet (the patch is against 1.4.3) | Not proposed yet. Open any menu with no item under the pointer and press Up: nothing happens, while Down selects the first item. |
| 0008 modal windows with xdg-dialog | feature (1.5) | none yet (the patch is against 1.4.3) | Not proposed yet. Optional at build time: needs wayland-protocols 1.36. |
| 0009 standard cursors with cursor-shape | feature (1.5) | none yet (the patch is against 1.4.3) | Not proposed yet; check first what `master` does. Optional at build time. |
| 0011 sticky keys and Super | fix (both branches) | `ede-1.4.3` | Not proposed; not checked against `master`. |
| 0012 no return arrow | EDE's choice | `claude/ede-1.4.3-dnd-icon` | Not to be proposed. |
| 0013 drag-and-drop icon | feature (1.5) | `claude/ede-1.4.3-dnd-icon` (on 1.4.3) | Not proposed. |
| 0014 empty preset name | bug fix (1.4 and 1.5) | `claude/ede-1.4.3-dnd-icon` (on 1.4.3) | Not proposed yet. |
| 0010 screen reader support | feature (1.5) | `ede-1.4.3` (on 1.4.3, not on `master`) | Not proposed. |
