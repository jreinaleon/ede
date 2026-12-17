# EDE Desktop 3.0 — State and restart point

Updated at the end of each session. There is **one** restart point, the next section; what each component does is in its own `CLAUDE.md`. Everything here is in English (see `00-directrices.md`, section 3).

## RESTART POINT (2026-12-17)

**8.1.7 (parity and hand-over) is implemented on branches `claude/8.1.7` (2026-12-17, Jose asked for all of it and to test afterwards): section 18 of `08-compositor.md` has the decisions and the order. Headless tests pass; NOTHING of it has been tried on the real screen, and the 8.1.6 list is still pending too. Jose runs the list at the end of the Tests section of `ede-compositor/CLAUDE.md`, merges with `--ff-only` and creates the two new GitHub repositories (`ede-input-conf`, `ede-shortcuts-conf`).**

**Where we were before 8.1.7:** the own compositor (`ede-compositor`, plan in [`08-compositor.md`](08-compositor.md), section 8.1) runs the EDE desktop and panel on the real screen of the VM `ede-sid`. Phases 8.1.0 to 8.1.4 are merged into `main` on GitHub. Phase 8.1.4 (window management, decisions in section 14 of `08-compositor.md`) was **tested on the real screen and accepted by Jose on 2026-12-17** ("everything is fine"), with the known problems listed below, none of them in the compositor. **8.1.5 (workspaces, taskbar, pager, Super+Tab) passed Jose's real-screen test on 2026-12-17 and is merged into `main` (compositor, `ede-core`, `ede`) and pushed.** **8.1.6 is implemented and merged into `main` (compositor and `ede`, 2026-12-17) with all headless tests passing (also ASan/UBSan, clang-tidy, `-fanalyzer`), but only the clipboard was checked on the real screen: the rest is NOT tested there** (list below, "Not tested on the real screen"). Decisions in section 17 of `08-compositor.md`.

### State of each phase

| Phase | What | Merged into `main` | Real screen (`ede-sid`) |
|---|---|---|---|
| 8.1.0 | backend, renderer, allocator, scene; CI | yes | n/a |
| 8.1.1 | windows, focus, move, console switch, exit | yes | tested 2026-12-16 (Alt+drag cannot be tested on this host) |
| 8.1.2 | IPC, `Db`, applier, `ready` | yes | tested 2026-12-16 |
| 8.1.3 | outputs, scale, layer-shell; panel and desktop on `Db` | yes (the three `Db` migrations were pushed on 2026-12-17) | tested 2026-12-16: desktop, panel, menus, layer keyboard, icon drag, dialogs save to `Db` |
| 8.1.4 | server-side frames, maximize, full screen, minimize, placement | yes | tested and accepted 2026-12-17: frames, move, resize, maximize, minimize, fixed-size and dialog windows, console switch with windows open (with the fixes below); known problems below |
| 8.1.5 | workspaces, foreign-toplevel, ext-workspace, Super+Tab | yes (section 16 of `08-compositor.md`) | tested and accepted 2026-12-17: taskbar (only the shown workspace), restore from minimized, pager, cycling |
| 8.1.7 | session, `CompositorSession`, system keyboard, pointer and cursor, `ede-output-power`, dialogs, `.deb` | no (branches `claude/8.1.7`, section 18) | not tested |
| 8.1.6 | lock, idle, clipboard, scale, cursor shape, activation | yes, before testing (section 17 of `08-compositor.md`) | only the clipboard so far (copy and paste between `foot` and FLTK works); the rest is pending, see below |

**Note:** the `claude/db-migration` branches of `ede-panel`, `ede-desktop` and `ede-desktop-conf` were merged into the local `main` of the VM clones and pushed by Jose on 2026-12-17 (GitHub `main`: `ede-panel` 543091a, `ede-desktop` 9cb29ad, `ede-desktop-conf` 7445080).

### Faults found on the real screen on 2026-12-17

1. **Panel as tall as the screen after a console switch and back.** Cause found and reproduced once in headless: with no output FLTK reports a screen of 0x0 with scale 0, so `ede-panel` retried every second asking for a layer surface of size 0x0; the compositor (wlroots does not check it) accepted it and, when the output came back, gave the panel the whole output. Fixed in two places, **both waiting for Jose's real-screen test**: `ede-compositor` branch `claude/layer-invalid-size` (protocol error `invalid_size` for a size of 0 on an axis not anchored to both edges; the `layers` test fails without it) and `ede-panel` branch `claude/panel-no-output` (no surface while there is no screen; based on the local `main`, so it includes the `Db` migration).
2. **Window shifted and smaller after F11 in foot and back** (left part and left border off screen). Not reproduced in headless (F11, maximize and restore all came back right, with and without a panel). `ede-compositor` branch `claude/8.1.4-debug` (pushed, not merged) logs the saved box and the geometry asked for with `--debug`. Next: Jose repeats it with `--debug` and writes down the exact keys; the log is `~/compositor.log`.

3. **Applications other than the panel and the desktop disappear after a console switch.** Cause (verified in the source, 2026-12-17): wlroots 0.19 and later destroy every connected output when the session is paused (`backend/drm/backend.c`, `handle_session_active`), so every client sees its `wl_output` removed (and a new one after the switch); 0.18 did not, which is why labwc 0.8.3 on Debian 13 never showed it. `ede-compositor` does not destroy the output (it only reacts to it) and labwc and tinywl do nothing about it either; upstream FLTK deletes every window that was on a removed output, so an FLTK application with one window exits cleanly. foot is not affected. Reproduced in headless with `ede-calc` on `ede-compositor` and on labwc 0.20.3 (with and without labwc's fallback output). Fix: patch 0006 of `ede-fltk` (branch `claude/keep-windows-on-output-removal`): the windows stay and only forget the screen. The compositor is left as it is; a fallback output is only an idea (section 15 of `08-compositor.md`). The FLTK with 0006 is installed in `~/ede-work/install` on `ede-sid` (2026-12-17).
4. **F11 does nothing in foot:** foot 1.28 has no default shortcut for full screen (`fullscreen=F11` in `[key-bindings]` of `foot.ini` adds one); not a compositor fault. A compositor key action `fullscreen-window` is an idea (section 15 of `08-compositor.md`).
5. **No applications in the panel's taskbar:** was expected until 8.1.5; the compositor now has `wlr-foreign-toplevel-management` (to confirm on the real screen).
6. **The start menu covers its own button** when it opens: this is the pending item "Panel popups relative to the panel edge" below; not started.

Also recorded in [`06-problemas-vm.md`](06-problemas-vm.md) (merged into `main`): point 17, the keyboard flag and layout are US although the system is Spanish (the default `keyboard.layout` in `ede-core/data/defaults.sql` is `us` and nothing reads the system configuration); point 18, the panel fault above. Not recorded anywhere else: the desktop icons overlap when a new one is put on an occupied cell (`ede-desktop`, to fix).

### Known problems (2026-12-17; none is a fault of the compositor as far as we know)

- **A blue line below a window while it is moved or resized, in `ede-sid` only.** It is the bottom border of the frame seen at a stale place. It is not in `grim` captures nor in the screenshots of the VM, it disappears after a console switch (full repaint), and `WLR_SCENE_DEBUG_DAMAGE=rerender` (repaint everything each frame) made it appear *more*. Everything points to the VM display (VMSVGA/vmwgfx with pixman, no 3D), not to the scene. Not reproducible in headless. Option to try: another graphics controller in VirtualBox; reopen only if it shows up on a real machine.
- **A white box with a dotted border that stays on the desktop after maximizing** (once, with the desktop menu open): it looks like the rubber-band selection of `ede-desktop` left behind (the release went to another surface). Jose could not reproduce it. Look at `ede-desktop` if it comes back.
- **`bash` in `foot` repeats its prompt many times while a border is dragged for a while.** `foot` signals the shell for every row or column the window crosses and `bash` redraws the prompt each time. The compositor asks a size for every pointer motion; asking only after the client committed the previous one (branch `claude/resize-throttle` of `ede-compositor`, local, not pushed) made it **worse** (probably `foot` delays the reflow while configures arrive quickly), so it was dropped. `resize-delay-ms` in `foot.ini` lengthens that delay. Leave it.
- **Window shifted and smaller after F11 in foot and back:** never reproduced; the `--debug` log of `claude/8.1.4-debug` stays ready. Jose's later tests (F11 with `fullscreen=F11` in `foot.ini`) came back right.
- Not part of 8.1.4: desktop icons overlap (`ede-desktop`), keyboard flag US (`06`, point 17), start menu covers its button (pending popup item).

### Open branches (none merged; Jose merges with `--ff-only` after testing)

| Repo | Branch | What | Pushed |
|---|---|---|---|
| `ede-compositor` | `claude/layer-invalid-size` | reject a layer surface of size 0 on an axis not anchored to both edges, with test | yes |
| `ede-compositor` | `claude/8.1.4-debug` | `--debug` log of full screen, maximize and restore | yes |
| `ede-compositor` | `claude/docs-state` | `CLAUDE.md` with the real state of each phase | yes |
| `ede-panel` | `claude/panel-no-output` | no layer surface without a screen | yes |
| `ede-fltk` | `claude/keep-windows-on-output-removal` | patch 0006: keep the windows of a screen that is removed; draft of the request to FLTK (not sent) | yes |
| `ede-compositor` | `claude/resize-throttle` | one size at a time during a resize: **dropped** (more prompts in `foot`); only local, can be deleted | no |
| `ede-compositor` | `claude/8.1.5` | workspaces, foreign-toplevel, ext-workspace, cycle-window, `workspaces` test | yes |
| `ede-core` | `claude/8.1.5` | default bindings for workspaces and cycling | yes |
| `ede` | `claude/8.1.5` | this state and section 16 of `08-compositor.md` | yes |
| `ede` | `claude/docs-english-status` | English-only rule in `00-directrices.md`, this file, and `08-compositor.md` translated with the findings of 2026-12-17 | yes |
| `ede-compositor`, `ede-core`, `ede-session`, `ede-screen-lock`, `ede-shutdown`, `ede-keyboard-conf`, `ede-applet-keyboard-layout`, `ede-appearance`, `ede-desktop`, `ede` | `claude/8.1.7` | 8.1.7, see section 18 of `08-compositor.md` (`ede-panel` has the branch but no change) | not yet pushed |
| `ede-input-conf`, `ede-shortcuts-conf` | `main` (local only) | new repositories; Jose creates them on GitHub and pushes (then CI) | no |

### Next, in order

1. **Old branches of `ede-compositor` (checked 2026-12-17):** `claude/layer-invalid-size` and `claude/8.1.4-debug` look unmerged to git, but their commits are already in `main` under other hashes (`6e56ddf`, `eb82380`; `src/layer.c` and `tests/layers.sh` are identical), so nothing is missing and both remote branches can be deleted. Other unmerged branches of `ede`: `claude/cloud-test-env`, `claude/problemas-vm-17-18` (old). The request to port the FLTK fix to branch-1.4 is drafted in `ede-fltk/upstream/output-removal-branch-1.4.md`; Jose sends it himself.
2. ~~Merge the three `claude/8.1.5` branches~~ done (2026-12-17). **Decided by Jose (2026-12-17): the default bindings in `defaults.sql` (Ctrl+Alt+Backspace, Ctrl+Alt+Fn, Ctrl+Alt+Left/Right, Ctrl+Alt+1..4) stay as they are, although they clash with the host's Cinnamon; he uses the virtual keyboard of VirtualBox. Do not reopen.** `ede-core` must be installed with its own prefix, `cmake -DCMAKE_INSTALL_PREFIX=$P`: the database path is compiled into `libedelib` (`cmake --install --prefix` is not enough and the panel starts without applets).
3. ~~Keyboard layout from the system (`06`, point 17)~~ done on `claude/8.1.7` (no default layout; the applier and the applet read `/etc/default/keyboard` when the user has none): to check on the real screen.
4. **Not tested on the real screen (8.1.6; Jose runs them, the list with exact commands is in the Tests section of `ede-compositor/CLAUDE.md`):** lock with `swaylock`; idle with `swayidle`; output off and on (with `wlopm`, or now `ede-output-power --off/--on`); idle inhibitor (a playing video); fractional scale `1.5` by IPC (frames sharp, buttons still click); cursor shapes and activation in Firefox. If any fails, fix it on `claude/<topic>`. (8.1.7 was built before these were tested, by Jose's decision.)
   - **Clipboard (tested 2026-12-17):** works between `foot` and FLTK. The middle button (primary selection) and Ctrl+V (clipboard) hold different data, as in every Wayland desktop; **FLTK on Wayland has no primary selection**, so text selected in an FLTK dialog cannot be pasted with the middle button (a patch for `ede-fltk` would be needed; not planned).
   - **`ede-dialog` crash (fixed, merged, not yet checked in the VM menu flow):** it opened a 0x0 window, which FLTK cannot map on Wayland (`mmap failed`, SIGSEGV, no dialog and a `core` file); `ede-help` with no browser showed nothing. Now a 1x1 window. To check: launch from the menu something with no executable installed and see the error dialog. `ede-dialog` must be rebuilt and installed in `~/ede-work/install` (`cmake --install`).
5. Done on `claude/8.1.7`, to check: panel popups (the compositor keeps them off the panel), overlapping desktop icons, lock shortcut Super+L, idle with `ede-output-power` instead of `wlopm`.
6. **Pending to test for 8.1.7 (Jose; all on the real screen unless said; exact steps in the Tests section of `ede-compositor/CLAUDE.md`, items 1 to 15, and the "Pruebas en la VM" of each component):** the start menu and volume popup do not cover the panel; `ede-output-power` and idle; Super+L; `ede-input-conf`; `ede-shortcuts-conf`; window frame colours in `ede-appearance`; `startede-compositor` from tty1 and from a display manager, with logout; the system keyboard (Spanish flag with no layout set); icons that do not overlap; `ede-dialog` from the menu; pointer settings in the applier log; the `.deb` on a clean sid VM; CI of the two new repositories; touchpad and mouse on real hardware. Installed in `~/ede-work/install` on 2026-12-17: ede-core 3.3, ede-session, ede-keyboard-conf, ede-desktop, ede-appearance, ede-input-conf, ede-shortcuts-conf, ede-compositor, ede-shutdown, ede-screen-lock, ede-dialog (the applets `ede-applet-keyboard-layout` is not rebuilt yet: rebuild it too).
7. 8.1.7 implemented (see above). After Jose's real-screen tests: fix what fails, merge, create the two GitHub repos (add CI), build the first `.deb` on a clean sid VM with `tools/make-deb.sh --deps` and install it. Then the daily-use period of the criterion of section 8 ("Jose uses it daily").

### How to resume

- Sessions with Jose run **inside `ede-sid`** (host `debian-ede`); no SSH needed. Repos in `~/ede-work/repos/`; install prefix `~/ede-work/install` (everything built with `tools/build-all.sh --prefix ~/ede-work/install`). The VM has no git identity: commit with `git -c user.name="Jose Reina Leon" -c user.email=jreinaleon@gmail.com`; it does have GitHub credentials.
- **Headless test**: `WLR_BACKENDS=headless WLR_RENDERER=pixman ede-compositor/build/ede-compositor --test-protocols`; `vinput` (from `tools/cloud/vinput.c`, built with `wayland-scanner` to `~/ede-work/test/vinput`; FIFO + `1280 720`) sends mouse and keyboard; `grim` takes screenshots; environment `XDG_RUNTIME_DIR=/run/user/1000` (or a private directory), `WAYLAND_DISPLAY=wayland-0`, `LD_LIBRARY_PATH` and `XDG_DATA_DIRS` with the prefix, a disposable `XDG_CONFIG_HOME`, and for the start menu `XDG_CONFIG_DIRS=<prefix>/etc/xdg` and `XDG_MENU_PREFIX=ede-`. `ctest --test-dir ede-compositor/build` runs the suite. Outputs can be unplugged with `output-remove NAME` and `output-add` through the IPC (only with `--test-protocols`).
- **Real screen**: the launch command, the ways out and the `polkitd` requirement are in the Tests section of `ede-compositor/CLAUDE.md`.
- The compositor is the base of the desktop from now on; the labwc session (`ede-session`) stays as it was.

## Project state outside the compositor

- **Split done and checked:** the 36 repos are on GitHub, public, with `main`, and **CI is green in all 36** (each component builds alone on a clean Debian 13). `edelib` is now `ede-core`; `ede` is the meta repo. The old branches (`cmake`, `master`, `claude/*`) stay in `ede-core` and `ede`. New: `efiler` and `ede-themes` (original code with its history, from `edeproject/svn`; no `CLAUDE.md`, CI or line in `tools/repos.txt` yet).
- **Documentation on GitHub** (2026-12-11): general documents in `ede/docs/`; the claude.ai project only keeps a document pointing here.
- **Test report from Jose (2026-12-15)** in [`06-problemas-vm.md`](06-problemas-vm.md). Done and merged (2026-12-15, tested in the VM): non-modal icon picker in `ede-desktop`, Enter in Create folder (`ede-core` 3.1), single instance (`ede-core`, `ede-desktop-conf`, `ede-keyboard-conf`), icon options and in-place renaming (`ede-core` 3.1.1), the layer-menu position fix (patch 0005 in `ede-fltk`, answered in fltk.coredev). Still open from that report: point 7 (options like Cinnamon), single instance in the other dialogs, the placement of dialogs at the top left (`cascade` and labwc `--merge-config`, branch `claude/placement-merge-config` of `ede-session`; labwc and labwc-tweaks configuration in [`07-configuracion-labwc.md`](07-configuracion-labwc.md), with decisions pending from Jose). `size_range(w, h, w, h)` does not stop maximizing in labwc (labwc#1294); with the own compositor a fixed-size window has no maximize button (8.1.4).
- **Deferred by Jose (2026-12-15) — future of edelib:** later, study how much of edelib can be replaced by FLTK 1.4 or external libraries. Two guides from Jose propose dropping edelib (`ede-core`) in favour of `std::`, sd-bus and pugixml, and organising components as an acyclic graph. The second already holds: no component depends on another to build, only on `ede-fltk`, `ede-core` and the panel SDK. The first clashes with the guidelines (each component only against edelib; D-Bus with `EdbusConnection`; 4.5 keeps xdgmime, sdbm and TinyScheme). Data: the other components use 40 of the 48 edelib headers; the most used are `Debug`, `Nls`, `Ede`, `MessageBox`, `Run`, `StrUtil`, `Window`, `IconLoader`, `WindowUtils`, `Resource` and `Directory`; nobody uses `DirWatch`, `MimeType`, `MenuBar` or `MenuTooltip`.
- **Pending desktop work, by order of Jose:**
  1. **`efiler`** (simple file manager; `06`, point 3): first port the original as it is (about 7700 lines; it uses the retired `edelib/String.h` and `List.h`, and `X11/xpm.h` and `FL/x.H` for the icon): build with CMake, browse, copy, move, delete to the trash and open with.
  2. **Super opens the start menu with any focus**, as in Cinnamon (`04`, "Pendiente en la VM" 1): a binding in the compositor and a notice to the panel.
  3. **Panel popups relative to the panel edge** (volume slider, start menu…): a common function in the `ede-panel` SDK.
  4. **Working desktop** (`03-orden-pruebas.md`): width of the taskbar buttons; launching programs; lock and idle (`swaylock` must not come out blank: EDE background or a dark colour with an indicator); keyboard and network; polkit agent.
  5. **Package:** adapt `tools/make-deb.sh` to the repos (and retire `build-ede.sh`); first `.deb` on a clean VM. **Decision (2026-12-11):** until Debian ships an FLTK with our patches (1.5, Debian 14 or backports) the package carries its own patched FLTK, built when the package is made (never at install time) and installed in `/opt/ede/lib` with RPATH, without clashing with the system `libfltk1.4`; when FLTK accepts the patches, move to a snapshot of `master`/1.5 with fewer patches, still private; when it reaches Debian, depend on the system one and retire `ede-fltk`. Later, with users: an own signed apt repository. The package must depend on `polkitd`.
- **After that:** `ede-themes` and the rest of the catalogue (`02-catalogo-aplicaciones.md`).
- **Reference VMs (original EDE, X11):** EDE 1.2 in `debian-ede` (port 2223) and EDE 2.1 in `debian-ede21` (port 2224) work, with `tools/legacy/build-ede1.sh` and `build-ede21.sh` (2026-12-14); their dialogs and utilities still have to be reviewed for the catalogue. See `05-vms-referencia.md`.
- **FLTK:** patches 0001/0002 and the test program (a014068) are under review in fltk.coredev (Albrecht; Manolo will review; Jose's messages are moderated: do not send twice); 0003 and 0004 still to propose; raising `FLTK_TAG` from 1.4.3 to 1.4.5 is a small pending item. The labwc#1294 report stays; wait for the answer.
- **Other pending:** rewrite `ede-about` and decide what to do with the references to equinox-project.org and the D-Bus names `org.equinoxproject.*` (propose the fork to the original authors or change the links); review the ~26 commits of `edeproject/ede` since 2016.

## Compositor 8.1.0 — versions and the measures of 5.1 checked (2026-12-16)

VM Debian forky/sid x86_64. **Compositor development VM:** `ede-sid`, a clone of "Debian 13 Instalación Limpia" moved to sid; access with `ssh ede-sid` (127.0.0.1:2225, user `jose`), passwordless sudo. **Versions:** wlroots 0.20.2, wayland 1.26.0, wayland-protocols 1.50, xkbcommon 1.13.1, pixman 0.46.4, fcft 3.3.3, SQLite 3.55.0, GCC 16.2.0, clang and clang-tidy 23.1.7, CMake 4.4.5, Ninja 1.13.2.

**Result:** the C23 binary opens backend (headless), renderer (pixman), allocator and scene; `ctest` passes in Release and with ASan+UBSan (no leaks) and it builds with `-Werror` and `gcc -fanalyzer`. `ede-compositor` is on GitHub (public) with CI (release, sanitizers, analyzer and clang-tidy, on `debian:sid`) green; it is in `tools/repos-next.txt` (separate list, Debian sid), not in `tools/repos.txt`; `build-all.sh` and the Debian 13 CI do not change (see `01-repositorios.md`).

| Measure of 5.1 | State |
|---|---|
| `-Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Wstrict-prototypes`, `-Werror` | works |
| `gcc -fanalyzer` | works, no warnings |
| `clang-tidy` | works; only `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` is off (false positive: it flags every `fprintf`) |
| `_FORTIFY_SOURCE=3`, `-fstack-protector-strong`, `-fstack-clash-protection`, `-ftrivial-auto-var-init=zero` | work (fortify only with optimisation; not in Debug) |
| `-fcf-protection` | **works with an addition:** the compiler emits `endbr64`, but glibc's start files in Debian carry no CET property and the executable was not marked; it is linked with `-z ibt -z shstk` and then shows `IBT, SHSTK` |
| PIE and full RELRO (`BIND_NOW`) | work |
| ASan and UBSan | work |
| Fuzzing of the IPC command parser | smoke test with a fixed seed in `ctest`; libFuzzer target (`-DEDE_FUZZ=ON`) untested in `ede-sid` (no clang fuzzer runtime) |
