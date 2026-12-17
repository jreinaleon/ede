# EDE Desktop 3.0 — Order of the tests

The cases of each component are in its `CLAUDE.md` ("Tests in the VM" or "Tests on the real screen"; ✅ tested · 🔶 not confirmed · ⬜ not tested · ❌ fails). This file only gives the order, from most to least important for a desktop that can be used every day (Jose's decision, 2026-12-09). What fails is fixed on a `claude/<topic>` branch of its repo, rebuilt (`tools/build-all.sh --only <repo>`) and tested again.

The tests are run on the real screen of the VM `ede-sid` (Debian sid, own compositor). The tests of the compositor itself (phases 8.1.6 and 8.1.7) are listed in the Tests section of `ede-compositor/CLAUDE.md` and in `STATUS.md`.

0. **Before going on:** the real-screen lists of 8.1.6 and 8.1.7 (see above), and what is still open in `04-fltk-patch-verification.md` ("Still to do in the VM").
1. **Create launcher** (`ede-desktop`), with the touch-ups Jose asks for.
2. **Launching programs:** start menu entries (`ede-applet-start-menu`), Run Program… (`ede-launch`), preferred applications (`ede-preferred-applications`); which browser opens the help (`ede-help`).
3. **Security:** lock and idle (`ede-screen-lock`, `ede-screensaver-conf`).
4. **Keyboard and network:** `ede-keyboard-conf` and the flag; Spanish keyboard in every window and in the lock screen; tray with `nm-applet --indicator` (`ede-applet-system-tray`).
5. **Robust session:** autostart and resolution change (`ede-session`, `ede-autostart`), several notifications (`ede-notify-daemon`).
6. **Time and looks:** `ede-timedate` (polkit), `ede-appearance`, `ede-desktop-conf`.
7. **Details of the panel and the desktop:** taskbar button menu, Hider, folders, sorting, renaming and deleting icons, hidden battery.
8. **Applications:** calculator, image viewer, help, tips, About, ede-dialog, crash reports.
9. **Package:** `tools/make-deb.sh` and its installation on a clean Debian sid VM.
