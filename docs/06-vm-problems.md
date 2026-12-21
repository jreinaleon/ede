# EDE Desktop 3.0 — Problems found in the VM

Report by Jose of 2026-12-15 (working VM, labwc session), split by component, with the later findings of 2026-12-17 (own compositor, VM `ede-sid`). When a point is fixed, it is moved to the `CLAUDE.md` of its repository ("Tests in the VM") and marked here. Translated to English and brought up to date on 2026-12-17: the numbering had two points 17; the keyboard flag is now **19**.

Legend: ❌ fails · 🔧 fixed on a branch, to test in the VM · 💡 improvement asked for · ✅ works · ❓ to clarify · 🔍 probable cause (read in the code, unconfirmed).

## Common to several components

1. ✅ **Several instances of the same dialog.** Tested in the VM in `ede-desktop-conf` and `ede-keyboard-conf` (2026-12-15); the other dialogs are missing. Clicking the panel flag several times opened several `ede-keyboard-conf`; `ede-desktop-conf` also allowed several.
   - 🔍 `ede-applet-keyboard-layout` (`KeyLayout.cpp`) calls `run_async("ede-keyboard-conf")` on every click, without checking anything.
   - **Done (2026-12-15):** `edelib::single_instance()` in `ede-core` 3.1. It does not use D-Bus: the first process reserves an abstract Unix socket per user and program; a second start passes its arguments to it, asks the compositor to raise the window with that app_id (wlr-foreign-toplevel-management, also if minimised) and exits. FLTK 1.4.3 has no xdg-activation. Applied in `ede-desktop-conf` (switches to the requested tab) and `ede-keyboard-conf`. Tested in the VM.
   - Still to apply to the other dialogs and configuration programs that must not open twice (`ede-appearance`, `ede-timedate`, `ede-preferred-applications`, `ede-screensaver-conf`, `ede-about`, `ede-conf`…): two lines in each `main()` and `find_package(ede-core 3.1)`.
2. ✅ **Dialogs and the calculator could be maximised**: when maximised a large empty area remained; they should not be maximisable.
   - History: under labwc, `size_range(w, h, w, h)` does **not** prevent maximising (checked 2026-12-15): FLTK sends equal `set_min_size` and `set_max_size` and labwc maximises anyway. Jose discarded removing the server decoration, blocking maximising from `rc.xml` and `un_maximize()` (2026-12-16), and asked about it in labwc#1294 (parked, see `STATUS.md`).
   - **Solved by the own compositor (8.1.4, accepted on the real screen 2026-12-17):** a window whose minimum size equals its maximum has no maximise button and no borders; a dialog (with a parent) has only the close button. The programs keep `size_range(w, h, w, h)` (`MessageBox` of ede-core, `IconDialog` of ede-desktop) as the "fixed size" signal.
   - To do: review every program with a fixed-size window (`ede-calc`, dialogs of `ede-desktop`, the `*-conf`, `ede-dialog`, `ede-about`…) and give it `size_range(w, h, w, h)`. A candidate for a rule in `00-guidelines.md`.
3. 💡 **A simple file manager is needed** to check the options being tested (folders, launchers, open with…). Jose's decision (2026-12-15): `ede-files` (catalogue no. 2) is brought forward, starting from the port of the original.

## `ede-desktop`

4. ✅ **Create launcher: the dialog froze when clicking the icon to change it.** Fixed on branch `claude/icon-picker` and tested in the VM (2026-12-15), with the touch-ups asked for: title like the menu, gear by default, and asking for it again brings it to the front in its place, with what was typed and with the focus. Afterwards, opening the panel menu left the desktop with only the background and the icons disappeared.
   - **Confirmed cause:** the theme is Papirus, with about 19 000 SVG of 64×64; `icon_chooser()` decoded all of them before showing the window, inside a modal loop of the desktop itself, and left them in the image cache.
   - **Done:** new non-modal picker (`IconPicker.cpp`): it lists only the names and decodes each icon when it becomes visible, little by little; categories, search, keyboard, double click and Browse. The launcher dialog is no longer modal, only one at a time, fixed size, Enter confirms. Also fixed: the desktop menu and the icon menu opened wrongly with a desktop dialog open.
5. ✅ **Create folder**: pressing Enter after typing the name did not create the folder or close the dialog. Cause: in `edelib::input()` OK was a normal button; fixed in `ede-core` (OK as `Fl_Return_Button`, also in `password()`).
6. ✅ Arrange icons.
17. ✅ **Desktop icons could not be renamed** (Jose, 2026-12-15): the entry was disabled in the code. Now Rename... in the icon menu (launcher: its Name; folder: on disk) and, as in Cinnamon, on the label itself: a click on the label of the selected icon or F2.
7. 💡 As in Cinnamon: **icon size**, **sort criteria** (name, type, date…), **orientation** of the placement and **switching automatic sorting** on or off.
20. ✅ **Icons overlapping** when a new one is put on an occupied cell (2026-12-17): `Desktop::place_free()` (8.1.7, to check on the real screen).

## `ede-desktop-conf` (Icons settings)

Fixes for 8–10 (2026-12-15): the font is saved by name (`label_fontname`), `font_chooser()` returned size 0 and did not open on the current font, the desktop did not measure the labels again on reload and the single click was not implemented. Tested in the VM.

8. ✅ **Label font and size changed nothing**, and reopening the dialog went back to the defaults.
9. ✅ **Label width** had no effect.
10. ✅ **"Engage with just one click"** had no effect (`one_click_exec` was read but never used).
11. ✅ Label and background colours, show or hide labels, wallpapers and the other desktop options.
12. ✅ Supports several instances (point 1). Tested in the VM: a single dialog that switches to the requested tab.

## `ede-applet-keyboard-layout` / `ede-keyboard-conf`

13. ✅ Several instances when clicking the flag (point 1). Tested in the VM (2026-12-15).
19. ✅ **The flag and the keyboard layout were English (US) although the system is Spanish** (Jose, 2026-12-17; `localectl`: `X11 Layout: es`). Cause: the default of `keyboard.layout` in `ede-core/data/defaults.sql` was `us` and nothing read the system configuration. Fixed in 8.1.7 (merged): no default layout; `ede-compositor-apply` and the applet read the user's value or the system keyboard (`/etc/default/keyboard`).
    - Passes on the real screen (Jose, 2026-12-21).

## `ede-session`

14. ✅ **No loading screen when logging in.** Not a matter of speed: EDE 3.0 has no loading screen. `evoke`'s was not used in the labwc session. Decided by Jose on 2026-12-21: leave it without one. The original splash went with `evoke` (commit `cf601e4`).

## `ede-screen-lock`

15. ✅ **Locking works**: typing the password lights a central grey circle in green in steps; Enter returns to the desktop. Still open from `STATUS.md`: it must not come out blank (EDE background or a dark colour).

## `ede-panel` and applets

16. ✅ The panel and the applets work; the start menu launches the programs and they open.
18. 🔧 **After switching to another tty and back, the panel filled the whole screen** (Jose, 2026-12-17, own compositor on `ede-sid`). Cause: with no output FLTK reports a 0×0 screen and `ede-panel` asked for a layer surface of size 0×0. Fixed in two places (both merged): `ede-panel` creates no surface while there is no screen, and the compositor refuses a size of 0 on an axis not anchored to both edges (`invalid_size`). Passed on the real screen (see `STATUS.md`).

## Report of 2026-12-21 (own compositor, `docs/pending-tests.md` up to 5.4)

21. ✅ **2.2: Super+L locks, but Jose could not unlock.** `swaylock` run by hand unlocked on 2026-12-20 (test 1.2): type the password and press Enter. To find out whether it is only that the locker shows nothing until a key is pressed (see point 15) or a real fault of the Super+L path. (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): The lock screen is dark and always shows the password ring and the keyboard layout (`ede-screen-lock`, also used by `ede-idle`). Whether unlocking works from Super+L is still to see.
22. ✅ **2.3: `ede-idle screen_off_after 1` does not turn the screen off.** `ede-idle` ignores those arguments: it reads `ede-idle.conf`. The test text was wrong and is corrected; to run again. (Passes on the real screen, Jose, 2026-12-21.)
23. ✅ **3.3: the Help entry opens Firefox on a page that does not exist** and shows no error. 🔍 The manual is not installed (`share/doc/ede/manual` is missing): `ede_manual()` of `ede-core` does nothing when `asciidoc` is not found, and `ede-help` does not check that the page is there. (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): `asciidoc-base` added to the build dependencies, so the manual is installed; `ede-help` says so when a page is missing.
24. ✅ **5.2: appearance changes do not reach everything.** (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): Menu items and pager numbers follow the text colour. A larger font size now scales the whole interface, also open windows, so nothing overlaps.
    - The items of the start menu ignore the text colour.
    - The font size applies only to `ede-appearance`, not to other programs; with a large font its own widgets no longer fit and texts overlap.
25. ✅ **5.3: themes.** (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): The dialog names the matching theme or "Personalized"; lists open downwards; "Defaults" restores everything (the "Default Light" theme, now with the factory sizes).
    - The theme choice shows "(current settings)": it should show the theme in use when the settings match a stored one, and something like "Personalized" when they do not.
    - The theme list does not always open downwards: the further down the chosen item, the higher it opens (🔍 standard `Fl_Choice` placement of FLTK).
    - "Defaults" does not restore the default colours. 🔍 `defaults_cb()` resets the three widget colours, style and font size, but not the frame colours, title bar height, cursor size or icon theme.
26. ✅ **5.4: High Contrast.** The text does not become large and the title bar does not become tall. The cursor grows only outside the `ede-appearance` window (not seen with Firefox or the volume mixer, which are not FLTK) and "Defaults" does not bring it back (🔍 point 25, last item). (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): Choosing a theme only fills the dialog: "Apply" is needed. The large text is point 24; the dialog has two columns so that it fits. Not fixed: the cursor over FLTK windows keeps its size until the program is started again.

Outside the numbered tests:

27. ✅ **`ede-timedate`, synchronise: the message box is wider than the screen**, and it should keep the focus until it is closed. 🔍 `message()` of `ede-core` uses `fl_message()`, which does not wrap, and the text is a single line; the box has no parent window.
    - Fix (2026-12-21): `message()`, `alert()` and `ask()` of `ede-core` wrap long lines; the compositor keeps a dialog above its window.
    - Passes on the real screen (Jose, 2026-12-21).
28. ✅ **Panel hider:** show that the pointer is over the fold/unfold button. 🔍 The applets use `AppletHover.h`; `Hider` does not.
    - Fix (2026-12-21): The Hider is shaded under the pointer.
    - Passes on the real screen (Jose, 2026-12-21).
29. ✅ **Keyboard layout:** activate a layout by double-clicking it. 🔍 The list of `ede-keyboard-conf` has no double-click action; only OK applies.
    - Fix (2026-12-21): A double click on a layout applies it.
    - Passes on the real screen (Jose, 2026-12-21).
30. ✅ Start menu opened with Super: the Up arrow does nothing (Down works). Cause: FLTK selects nothing with Up when no item is selected. (Passes on the real screen, Jose, 2026-12-21.)
    - Fix (2026-12-21): patch `0007` of `ede-fltk`.
31. ✅ The window behind a modal message could still be selected. Cause: nothing told the compositor that the dialog was modal.
    - Fix (2026-12-21): `xdg-dialog-v1` in the compositor and patch `0008` of `ede-fltk`.
    - Passes on the real screen (Jose, 2026-12-21).
32. Jose sees the left edge of the first letter of the `ede-timedate` message slightly blurred, perhaps one pixel cut. Not reproduced in headless captures (zoomed, with Jose's settings).
    - 2026-12-21: also the "K" of "Keep". Enlarged pixel by pixel the glyphs are whole: the antialiasing spreads a vertical stem over two columns. No change.
33. ✅ Desktop icons for the trash (with papers when it has content) and the home folder, with a setting to hide them; a way to the personal files from the start menu.
    - Done (2026-12-21): tests 4.6 and 4.7 of `pending-tests.md`.
    - Passes on the real screen (Jose, 2026-12-21).
34. Arrow keys do nothing in the context menus of the desktop (seen headless by Claude). Not looked into.
35. ✅ A large cursor shows over the desktop but not over FLTK windows (Jose, 2026-12-21). Cause: FLTK drew its own cursor at the size of the session start.
    - Fix (2026-12-21): patch `0009` of `ede-fltk` (cursor-shape). Headless: size 48 applies at once over a window already open.
    - Passes on the real screen (Jose, 2026-12-21).
36. ✅ The Delete key did nothing on desktop icons (Jose, 2026-12-21).
    - Done (2026-12-21): moves the selected icons to the trash after asking.
    - The keyboard never reached the desktop (F2 neither): the compositor gave it on click to top and overlay layers only. Fixed in `ede-compositor`.
    - Passes on the real screen (Jose, 2026-12-21).
37. ✅ Desktop icons on top of each other after hiding and showing the system icons, and maybe after a scale change (Jose, 2026-12-21).
    - Done (2026-12-21): icons take the nearest free place in both cases.
    - Passes on the real screen (Jose, 2026-12-21).
38. Seen headless at scale 3 (Claude, 2026-12-21): an icon at the bottom edge can end up behind the panel (the desktop does not know the panel height), and the panel applets draw over each other when the screen is that narrow. Not fixed.
