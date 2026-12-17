# Verification of FLTK's Wayland patches (layer-shell, menus, tooltips)

Plan given by Jose on 2026-12-10 to audit the FLTK patches (`ede-fltk/patches` on 1.4.3; branches of the fork `jreinaleon/fltk` on `master`). **Done in the cloud on 2026-12-10**, with VM checks on 2026-12-11 (labwc 0.8.3). Translated to English and condensed on 2026-12-17: the commit hashes of the old monolithic repository were dropped (the fixes now live in the repositories of each component) and the findings that no longer matter were shortened.

Legend: ✅ done · 🔶 partly · ⬜ pending.

**Conclusion:** patches 0001–0003 produced no failure, neither of protocol, of memory nor of behaviour. The tests uncovered one bug of FLTK 1.4.3 (new patch **0004**) and nine of EDE, all fixed. Later patches: 0005 (button coordinates, found in the VM) and 0006 (windows kept when their screen is removed, found with the own compositor on 2026-12-17). The state of each patch upstream is in the README of `ede-fltk`.

## Test environment (cloud)
- labwc 0.7.1, sway 1.9 and weston 13, all headless; 1280×800 output; `WAYLAND_DEBUG` traces; screenshots with `grim`.
- FLTK + edelib + EDE built with `-fsanitize=address,undefined -g -O1 -Wall -Wextra` in a separate prefix.
- Input with **`vinput`**, a client of our own with persistent virtual mouse and keyboard. With `wlrctl`/`wtype` the seat loses the mouse or the keyboard after each command and the menu tests give false failures.

## 1. Patch integrity and build
- ✅ The patches apply cleanly on 1.4.3 (`git am`) and on `master` (fork branches); 0001–0004 checked on a clean clone of `release-1.4.3`.
- ✅ Each commit builds on its own, Wayland only. `master` + 0004 builds without warnings.
- ✅ **FLTK + edelib + EDE with ASan/UBSan**: none of the 2048 `-Wall -Wextra` warnings falls on the lines of the patches. Scales, menus, tooltips, Hider and closing ran without ASan or UBSan errors. Leaks found and fixed, none in FLTK: `EdbusConnection` did not free the error of a failed connection; the XDG menu reader lost the root node of the second pass; ede-about lost a copy of a text and left a byte uninitialised.
- 🔶 ASan *ODR violation* warning: a static edelib is in `ede-panel` and in every applet `.so` at the same time, so there are two copies of the singletons. Not FLTK's fault (with a shared `ede-core` it may be solved already; to check).

## 2. Protocol and `layer_surface` life cycle
- ✅ Start-up sequence seen in traces; no `wl_display.error` in labwc 0.7.1/0.8.3 or in sway.
- ✅ **200 `hide()`/`show()` cycles** of a layer window (program `layer_test`, with ASan): 201 `get_layer_surface`, 201 `zwlr_layer_surface_v1.destroy`, 201 `wl_surface.destroy` and 201 buffers created and destroyed; no errors or leaks. A test program cannot use `Fl::run()`, which ends as soon as no window is visible.
- ✅ **Degradation without layer-shell (weston)**: `fl_wl_layer_shell_available()` = 0 and the window stays an undecorated `xdg_toplevel`; panel and desktop start and close cleanly. FLTK had to be fixed first: **any** FLTK 1.4.3 program crashed at start-up on headless weston, which announces `wl_data_device_manager` without `wl_seat` (the seat was created without initialising `pointer_outputs`). That is **patch 0004**.
- ✅ **`closed` event**: labwc 0.7.1 does not send it; sway does (`closed` → `FL_CLOSE` → `destroy`). With the default callback the **panel and the desktop quit**; fixed in EDE: only the surface is destroyed and it is created again a second later, on another output or when one comes back. Tested in sway switching one output, both, and back on.

## 3. Menus, submenus and `xdg_popup_grab`
- ✅ Menu and submenus close on a click outside; Escape closes the submenus first (VM, labwc 0.8.3).
- ✅ Tooltips carry no grab.
- ✅ **12 rounds in sway** alternating opening with the mouse or with Super and closing with a click outside, an option or Escape: **12/12 first-time openings**, every popup destroyed after each closing.
- ✅ **Grab serial**: matches the click's when opened with the mouse and the key's when opened with Super.
- EDE faults seen in the rounds and fixed: the panel dropped a click when `Fl::belowmouse()` was the panel itself (after an `enter` with no motion); Super only opened the menu if the button had the focus.
- 🔶 **labwc 0.7.1**: as soon as another window takes the keyboard focus, the on-demand panel does not get it back on a click, so it no longer receives Super or Escape. sway does return the focus. Checked in 0.8.3 in the VM (works). Not relevant for the own compositor.

## 4. Tooltips without pointer input
- ✅ Empty input region (patch 0003); the wheel and the click reach the applet with the tooltip visible (cloud and VM).

## 5. HiDPI, fractional scale and dynamic changes
FLTK 1.4 has **two scalings**: the output scale (`wl_output.scale`, integer) goes through `set_buffer_scale`, and `Fl::screen_scale()` is **FLTK's zoom** (`FLTK_SCALING_FACTOR`, Ctrl +/−).
- ✅ **Output scale 1–2 on the fly**: one `configure` per change (no loops), correct logical width, exclusive zone respected, menus and tooltips well placed. Repeated with ASan.
- ✅ **FLTK zoom 1.25–2**: height and exclusive zone 43/52/61/70 px, no loops.
- 🔶 **1 px with zoom 1.75**: a 1281 px buffer for 1280, the right border is lost. It is the same `ceil` as in normal FLTK windows and only happens with a non-integer zoom; not fixed (could be with `wp_viewporter`).
- ✅ **Hider on the fly**: with scale ≠ 1 the panel disappeared; fixed in `ede-panel`.
- ⬜ Edge case: changing the resolution **with the panel folded** (pending in `ede-panel`).

## Other faults found on the way
- With **SIGTERM** the panel and the desktop did the whole shutdown inside the signal handler (use after free, hang). Now the signal only writes to a *self-pipe* and the shutdown runs in the main loop.
- FLTK 1.4.3 crashes (`wl_keyboard_modifiers`, null `xkb_state`) if the compositor sends `modifiers` without a keymap; `master` already guards it; check when moving to 1.4.5.

## Tests in the VM (2026-12-11, labwc 0.8.3)
Program `test/wayland_layer_shell.cxx` (branch `wayland-layer-shell` of the fork) built against the fork:
- ✅ 1 start-up, 2 exclusive zone, 3 margin, 4 menus and submenu, 5 closing with a click outside and with Escape, 6 tooltip without stealing the click, 7 on-demand keyboard focus, 9 scale 1.5.
- ✅ **8 background menu**: a FLTK fault (a click after the compositor closed the menu reopened it in its old place), fixed with **patch 0005** and checked in the VM.
- Seen: the menus of an `Fl_Menu_Button` are placed relative to the button, not to the window edge, so in a panel they cover a few px of the edge. Normal FLTK behaviour; the compositor now keeps layer popups inside the free area of the output (8.1.7).

## Still to do in the VM
1. ❌ **Super opens the start menu with any focus** (as in Cinnamon): not implemented. The key reaches the session but the applet only serves it when the panel has the keyboard focus. Plan: a binding in the compositor that tells the panel (see `08-compositor.md`, section 5, and `STATUS.md`).
2. Disconnecting the monitor cannot be tested in the VM; covered in the cloud with sway.
