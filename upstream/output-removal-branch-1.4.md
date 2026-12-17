# DRAFT — not sent. Request to port the "do not delete windows on screen removal" change to branch-1.4

To: fltk.coredev
Subject: Wayland: windows are deleted when a screen is removed (1.4.x); master changed it, but master has a use-after-free

(Written 2026-12-17. To be sent by Jose after testing on the real screen. Everything below was run on 2026-12-17 on Debian sid, wlroots 0.20.2, compositor `ede-compositor` (wlroots-based) in headless mode; "ASan" means FLTK and the client built with `-fsanitize=address`.)

## What happens

With FLTK 1.4.3, 1.4.5 and branch-1.4, `registry_handle_global_remove()` deletes every window that was on the removed `wl_output` (`delete win->fl_win`, marked `//TODO to be tested`). An application with a single window therefore exits (status 0, no message) as soon as its only screen goes away.

This is not an exotic case any more: wlroots 0.19 and later destroy every connected output when the session is paused, i.e. when the user switches to another console (`backend/drm/backend.c`, `handle_session_active`: `wlr_output_destroy()` for each connected connector; 0.18 did not do this). After the switch back the output exists again. So an FLTK application on a wlroots 0.19+ compositor can be expected to disappear on a Ctrl+Alt+Fn round trip (we saw it on our own compositor with a real console switch; labwc and sway were not tried with a real console switch, see below). Reproduced with `ede-calc` (a plain FLTK window) on our compositor (real console switch, and in headless by removing the only output) and on labwc 0.20.3 (headless, removing the only output with labwc's `VirtualOutputRemove`, with and without its fallback output). foot survives.

## What master does

FLTK master no longer deletes the windows: commit 6b9fb46b ("Wayland: improve support of addition/removal of displays while FLTK runs", ManoloFLTK, 2025-03-16) removes the loop. Related commits of the same series: 2d9cf4d8 (2025-03-13), 3f471295 (2025-03-17), ea54607c (2026-10-23, screen-less situation, #1615).

## Why a plain port is not enough

1. **Master itself has a use-after-free with wlroots compositors.** After the loop is gone, `registry_handle_global_remove()` frees the `output` but the windows still have it in their `outputs` list (`struct surface_output`). The code relies on the compositor sending `wl_surface.leave` before the global goes away. wlroots does not: when an output is destroyed, `surface_handle_output_destroy()` only frees its own bookkeeping and sends no `leave` (`types/wlr_compositor.c`). When the output comes back, `output_done()` flushes the window and `Fl_Wayland_Window_Driver::wld_scale()` reads `s_output->output->wld_scale` from freed memory.
   ASan, FLTK master ed281e04, `test/hello`, remove and add the only output:
   ```
   ERROR: AddressSanitizer: heap-use-after-free ... READ of size 4
     #0 Fl_Wayland_Window_Driver::wld_scale()  Fl_Wayland_Window_Driver.cxx:2300
     #1 Fl_Wayland_Window_Driver::make_current()
     ...
   freed by: registry_handle_global_remove  Fl_Wayland_Screen_Driver.cxx:1477
   ```
   Without ASan master "survives" only because the freed memory is still readable.
2. **The same happens if only that hunk is applied to 1.4.3** (ASan, `ede-calc`, first remove/add cycle: same trace, `wld_scale()` after `registry_handle_global_remove()`).
3. **The commits do not cherry-pick onto 1.4.3**: 2d9cf4d8 and 6b9fb46b both conflict in `Fl_Wayland_Screen_Driver.cxx` (and 6b9fb46b in `Fl_Wayland_Window_Driver.cxx`) on a clean `release-1.4.3`.

## What we propose

A small change that does what master does (keep the windows) and also forgets the removed screen in each window's list before freeing it. Against 1.4.3 (our patch 0006, `ede-fltk`):

```diff
diff --git a/src/drivers/Wayland/Fl_Wayland_Screen_Driver.cxx b/src/drivers/Wayland/Fl_Wayland_Screen_Driver.cxx
index 3fc7f37..5b1a94c 100644
--- a/src/drivers/Wayland/Fl_Wayland_Screen_Driver.cxx
+++ b/src/drivers/Wayland/Fl_Wayland_Screen_Driver.cxx
@@ -1172,7 +1172,11 @@ static void output_scale(void *data, struct wl_output *wl_output, int32_t factor
   while (win) {
     struct wld_window *xid = fl_wl_xid(win);
     struct Fl_Wayland_Window_Driver::surface_output *s_output;
-    // get 1st screen where window appears
+    // get 1st screen where window appears (none while its screen is away)
+    if (wl_list_empty(&xid->outputs)) {
+      win = Fl::next_window(win);
+      continue;
+    }
     s_output = wl_container_of(xid->outputs.next, s_output, link);
     if (xid->custom_cursor && output == s_output->output) {
       Fl_Wayland_Window_Driver *driver = Fl_Wayland_Window_Driver::driver(win);
@@ -1344,17 +1348,19 @@ static void registry_handle_global_remove(void *data, struct wl_registry *regist
   Fl_Wayland_Screen_Driver *scr_driver = (Fl_Wayland_Screen_Driver*)Fl::screen_driver();
   wl_list_for_each_safe(output, tmp, &(scr_driver->outputs), link) { // all screens
     if (output->id == name) { // the screen being removed
-      again:
+      // A window that was on this screen is not deleted: the screen can come back (the
+      // compositor removes its outputs while the user is on another console) and the
+      // window stays mapped, waiting for it. Only forget the screen in the window's list.
       Fl_X *xp = Fl_X::first;
       while (xp) { // all mapped windows
         struct wld_window *win = (struct wld_window*)xp->xid;
-        struct Fl_Wayland_Window_Driver::surface_output *s_output;
-        wl_list_for_each(s_output, &win->outputs, link) {
+        struct Fl_Wayland_Window_Driver::surface_output *s_output, *s_tmp;
+        wl_list_for_each_safe(s_output, s_tmp, &win->outputs, link) {
           if (output == s_output->output) {
-            delete win->fl_win;
-            goto again;
+            wl_list_remove(&s_output->link);
+            free(s_output);
           }
-      }
+        }
         xp = xp->next;
       }
       wl_list_remove(&output->link);
-- 
2.55.0

```

(The second hunk, in `output_scale()`, avoids `wl_container_of()` on an empty list for a window that has no screen at the moment; master has the same unguarded code there, which only matters for windows with a custom cursor.)

Tested with this change (ASan, shared FLTK, `ede-calc` on our wlroots-based compositor): 5 cycles of removing and re-adding the only output, no ASan report, the window is still there and redrawn. Without it the application exits at the first removal.

Not tested: compositors that do send `wl_surface.leave` before removing the global (Mutter, KWin, sway): the change should be harmless there (the entry is already gone and the loop finds nothing), but we have not run it; and more than one screen.

## Request

1. Could the fix for the use-after-free (forget the removed screen in each window's `outputs` list in `registry_handle_global_remove()`) go into master? We can send a patch against master.
2. Could "do not delete the windows of a removed screen" (together with that fix) be ported to branch-1.4? A cherry-pick of 6b9fb46b does not apply, so it would be a separate small commit like the one above. Without it, FLTK applications on Wayland die whenever a wlroots 0.19+ compositor pauses the session.

Jose Reina Leon
