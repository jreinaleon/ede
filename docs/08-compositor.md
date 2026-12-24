# EDE Desktop 3.0 — Plan for the own compositor (`ede-compositor`)

Item **8.1** of the plan. Sub-items are quoted as 8.1.N. Written and reviewed point by point with Jose on 2026-12-16. Translated to English on 2026-12-17 (see `00-guidelines.md`, section 3); the decisions below are kept as they were taken.

**State:** plan reviewed, D0–D3 decided. Phases 8.1.0 to 8.1.7 are merged into `main` (8.1.0 to 8.1.5 accepted on the real screen; 8.1.6 and 8.1.7 not tested there yet); the state of each phase, what is tested on the real screen and what is open is in `STATUS.md` (that file is the single restart point; this one is the plan and the decision log).

## 1. Principles

- Stacking (not tiling) compositor on top of wlroots. Reference for behaviour: Cinnamon.
- Do not bloat: a protocol or feature goes in only when something that is used needs it.
- **Pure Wayland only: no XWayland.** What only works on X11 does not start.
- **Zero duplication:** the standard protocol first; own IPC only for the rest.
- The compositor does not read the database or any EDE configuration file.
- Reimplementation step by step: the parts of EDE are adapted when their turn comes.
- **C23**, CMake, own repo `ede-compositor`, GPL-2+ (Jose, 2026-12-16). The rest of EDE stays in C++ because FLTK is C++.
- Security to the maximum (section 5.1).

## 2. Rule for all of EDE: nothing configurable in the code

- Values (colours, sizes, times, paths, programs), all keys and combinations (mouse too) and the texts are configured outside the code.
- In the code there are only **safeguards**, which act if no configuration arrives: switching console, leaving the session, a basic keyboard, readable colours and the English texts marked with `_()`.

## 3. Configuration and texts: SQLite

| Database | Contains | Written by |
|---|---|---|
| The package's, read-only (`PREFIX/share/ede/`) | default values and translations | the installation |
| The user's (`~/.config/ede/ede.db`) | only what the user changes | the user, through EDE |

- Both are queried together with `ATTACH DATABASE`. There are no foreign keys between databases: references are checked when the package is built.
- **Only `ede-core` talks to SQLite**; the programs use edelib. `ede-core` is the first thing to be migrated.
- **No `.conf` files**, neither imported nor living side by side: a program is not started until it is migrated.
- Texts: `_()` with the English in the code, `xgettext` and `.po` files as source material; when the package is built they are loaded into the database. At run time no `.mo` files are used. Each program loads only its own texts and its own language (about 300 distinct texts today).
- Plurals: EDE uses none today. The table reserves the plural-form number; the `Plural-Forms` evaluator is written when it is needed.
- Pending: `ede-calc` uses only FLTK, without edelib; to follow the rule it would have to use `ede-core` or stay as an exception.
- A fault seen in the code, not reproduced: `edelib::Config::save()` creates the temporary file in the working directory and not next to the destination.

## 4. Platform and way of working

- **wlroots 0.20, the distribution's.** Work only happens on distributions that ship it; no private copy is built. Debian 13 is outside the plan.
- Development in a VM with **sid**, over SSH from the Claude desktop application.
- EDE's private libraries (the patched FLTK) only through RPATH (not `LD_LIBRARY_PATH`).
- **Branches (decided 2026-12-16, changed in practice):** it was planned to work in a `next` branch of each repo and leave `main` untouched until the reimplementation was complete. It was **not done that way**: the work went in `claude/8.1.N` branches that Jose merged into `main` after testing, so there is no `next` branch anywhere. `tools/repos-next.txt` is a different thing: the list of repositories that need Debian sid.

## 5. Compositor

**Inside:** outputs and hotplug; layered scene; input, focus and shortcuts; 4 workspaces; placement, snapping to edges and decorations; console switching and a clean exit.

**Outside:** panel, desktop and menus, launcher, notifications, lock, configuration.

- **Start-up:** the compositor starts the minimum (screen, Wayland loop, IPC; black screen and no input), launches the applier, receives the configuration and `ready`, turns the input on and the desktop is launched. Without `ready` after a few seconds, it goes on with the safeguards.
- **Windows:** 4 workspaces and moving between them, Super+Tab, maximize, minimize, close, full screen, snapping to edges, always on top or below. **Out:** roll-up and a window on all workspaces.
- **Decorations** in the compositor (`xdg-decoration`): title, minimize, maximize, close and borders; colours of the current EDE theme; buttons drawn by code. Fixed-size dialogs cannot be maximized. Some applications always draw their own bar.
- **Title text:** fcft and pixman (no pango or cairo), in a separate module so that it can be changed. Limitation: right-to-left text.
- **Window menu:** postponed.
- **Super** opens the start menu whatever has the focus: the compositor gives the keyboard to the panel and hands it the key (to be checked with FLTK).
- If the lock program dies, the screen stays covered.

Technical notes: in C no bridge is needed for the wlroots headers; each `wl_listener` is removed explicitly in the function that destroys its object; start from `tinywl` (CC0) and use `dwl` (GPL-3) only as reading.

### 5.1 Security (it also holds for the C++ of the rest of EDE; checked in 8.1.0 with GCC and wlroots 0.20)

- Warnings: `-Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Wstrict-prototypes`; `-Werror` in CI.
- Analysis: `gcc -fanalyzer` and `clang-tidy` in CI.
- Hardening: `_FORTIFY_SOURCE=3`, `-fstack-protector-strong`, `-fstack-clash-protection`, `-fcf-protection` (amd64, also linking with `-z ibt -z shstk`: glibc's start files in Debian carry no CET property), `-ftrivial-auto-var-init=zero`, PIE and full RELRO. Dependencies are included as system headers (`-isystem`) so that warnings and clang-tidy look only at our code.
- Tests: ASan and UBSan in every phase; fuzzing of the IPC command parser.
- Code: every allocation and every system call is checked; strings always with a length; what arrives through the socket is untrusted.

## 6. IPC

Socket `$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`, mode `0600`, `SO_PEERCRED`, in the `wl_event_loop`, lines of at most 1024 bytes (longer ones are dropped whole).

Commands: `set <key> <value>`, `bind`/`unbind` (an internal action, `exec` without a shell, or send to the panel), `ready`, `exit`. Reply `ok` or `error <reason>`. **No window or monitor events**: `foreign-toplevel`, `ext-workspace` and `wl_output` already give them.

The applier reads the database, sends the commands and ends.

## 7. Protocols

| Protocol | What for | Item |
|---|---|---|
| xdg-shell | applications | 8.1.1 |
| virtual-keyboard, virtual-pointer | tests (`vinput`) | 8.1.1 |
| screencopy | screenshots (`ede-screenshot`, `grim`) and recorders | 8.1.1 (tests), always on since 2026-12-23 |
| wlr-layer-shell, xdg-output | panel, desktop, notifications | 8.1.3 |
| xdg-decoration | decorations | 8.1.4 |
| foreign-toplevel, ext-workspace-v1 | taskbar, pager, single instance | 8.1.5 |
| ext-session-lock, ext-idle-notify, idle-inhibit, output-power | lock and idle | 8.1.6 |
| data-device, primary-selection, viewporter, fractional-scale, cursor-shape, xdg-activation | Firefox and the rest | 8.1.6 |
| output-management | `ede-display-conf` (added 2026-12-23) | 8.2 |
| data-control (ext and wlr) | clipboard history (`ede-applet-clipboard`), `wl-copy`, `wl-paste` (added 2026-12-23) | 8.2 |

**Screen capture (Jose, 2026-12-23):** `wlr-screencopy` is offered to every client, as sway and labwc do, so `grim`, `ede-screenshot` and recorders work; the cost is that any program of the session can read the screen. The alternative is to open capture only to EDE's own tool (the compositor starts it on a private connection and hides the global from everyone else, `wl_display_set_global_filter`). Jose: **if that restriction is later recommended for security, implement then the tools it needs** (that connection, and whatever must replace `grim` and the recorders).

**Clipboard (2026-12-23):** data-control is offered to every client, so `wl-clipboard` and the history work; the cost is the same as with screen capture: any program of the session can read and change the clipboard without having a window. Restricting it would go the same way (a global filter).

These wait until something uses them: input methods, pointer capture (games), gamma-control.

## 8. Phases

Each phase ends when it meets its criterion, on the sid VM and with no ASan/UBSan errors. Order approved by Jose on 2026-12-16.

| Item | Content | Done when |
|---|---|---|
| **8.1.0** | Repo, sid VM, wlroots 0.20, CMake, security measures and CI | a C23 binary opens backend, renderer and scene |
| **8.1.1** | `tinywl` rewritten: windows, focus, move, resize, VT, exit; nested and headless; safeguards only | `foot` is used in a real and in a nested session |
| **8.1.2** | SQLite layer in `ede-core`, IPC, start-up with `ready`, applier | shortcuts and keyboard come from the database |
| **8.1.3** | Several outputs, hotplug, scale, layer-shell, popups; migrate panel and desktop | the EDE desktop works on the compositor; 100 output cycles without failures |
| **8.1.4** | Decorations and window management | windows can be handled with the mouse alone |
| **8.1.5** | Workspaces, foreign-toplevel, ext-workspace, Super+Tab | taskbar and pager work |
| **8.1.6** | Protocols for the daily session | lock, idle, copy and paste, and scale work |
| **8.1.7** | Parity and hand-over (`ede-session`, `edelib::CompositorSession`) | Jose uses it daily; `.deb` (implemented 2026-12-17, section 18; waiting for the real screen) |

The other programs are migrated to SQLite as they are needed.

## 9. What changes when leaving labwc

- labwc-tweaks stops being valid: mouse and touchpad, cursor, theme and shortcuts need dialogs of our own (done in 8.1.7: `ede-input-conf`, `ede-shortcuts-conf`, window frames in `ede-appearance`; section 18).
- The maintenance of following each wlroots version passes to EDE.
- The labwc#1294 PR is only useful while labwc is the compositor.

## 10. Decisions

| | Question | State |
|---|---|---|
| D0 | Is labwc replaced? | yes (2026-12-16); labwc stays in `main` until 8.1.7 |
| D1 | Configuration | SQLite (section 3) |
| D2 | Text of the titles | fcft and pixman |
| D3 | Own compositor on Debian 13? | no: outside the plan |

## 11. Technical decisions of 8.1.1 (2026-12-16)

Taken by Claude without contradicting this plan (Jose's rule: Claude decides the technical side and it is written down here). Details of the code are in the `CLAUDE.md` of `ede-compositor`.

- **Code:** `main.c`, `output.c`, `view.c`, `input.c` and `server.h`. Base: `tinywl` (CC0). **dwl (GPL-3) is only read** for behaviour, with no code copied; from it: the release of a key that the compositor consumed does not reach the client, compositor shortcuts do not repeat (a held console-switch key brought the screen back) and the focus passes to another window when the one that had it closes.
- **Fixed safeguards** (until 8.1.2 brings the configuration): Ctrl+Alt+F1–F12 switch console, Ctrl+Alt+Backspace leaves, Alt+drag with the left button moves and with the right one resizes (there is no other way to handle windows until the decorations of 8.1.4); a basic keyboard, repeat 25/600, a 24 px cursor and the preferred mode of each output.
- **Command line** (it does not count as configurable: it belongs to whoever launches it): `--init-only`, `--debug`, `--timeout S`, `--test-protocols` and `-- PROGRAM [ARGS]` (`execvp`, no shell).
- **Test protocols only with `--test-protocols`:** virtual-keyboard, virtual-pointer and screencopy (as in section 7) and **xdg-output, brought forward from 8.1.3** because `grim` without it sees a 0×0 screen. Without the option no client can inject input or capture the screen.
- **Move and resize at the client's request:** it requires the serial of the click it received and that it has the pointer; the origin surface is not checked because the title bar drawn by the client is a subsurface.
- **Popups** without an xdg parent: rejected (layers arrive in 8.1.3).
- **clang-tidy:** `bugprone-signed-bitwise` is switched off (wlroots flags are signed enums) and, earlier, `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` (it flags every `fprintf`). The measures of 5.1 all stay on.
- **Tests:** `ctest` with `init-only` and `headless-foot` (real foot, capture with `grim`, clean exit), also with ASan/UBSan, and CI runs them. Testing input with `vinput` (no modifiers) moves a window by dragging its title bar; shortcuts with Ctrl/Alt can only be tested by hand in the VM.
- **VM:** the `adwaita-icon-theme` cursor theme is installed; without it the cursor is not seen.
- **Real screen (2026-12-16):** with `WLR_RENDERER=pixman` the compositor starts on DRM in the VM `ede-sid` (`vmwgfx`) and opens a foot window with no errors. The VM has no 3D: without that variable it fails at once (neither GLES2 nor Vulkan) and the error only goes to the log. Still to check by hand: the cursor, typing, Alt+drag and leaving with the keyboard. Launching it over SSH needs a free console (tty8; tty2 has a getty and fails with `VirtualTerminalAlreadyTaken`); the command is in the `CLAUDE.md` of `ede-compositor`.
- **Shortcuts and the laptop:** Ctrl+Alt+Fn and Ctrl+Alt+Backspace clash with the system keys of Jose's laptop (his graphical session was spoiled while testing, cause not confirmed). In the VM they are sent from the VirtualBox menu (*Input → Keyboard → Insert…*). **Pending for 8.1.2:** choose safeguards that do not clash with the host.
- **3D in the VM:** postponed; the GLES2 renderer will be tested on real hardware before 8.1.7.
- **Console switch (2026-12-16):** `logind` denied it (`Permission denied`) because the VM had no `polkitd`; now installed, the test still has to be repeated. **EDE's package must depend on `polkitd`.** Alt+drag cannot be tested on this host either (the laptop keeps that combination); dragging foot's title bar does move the window. In 8.1.2 the safeguards are chosen counting on that clash.

## 12. Technical decisions of 8.1.2 (2026-12-16)

Jose left Claude to choose the safeguards and fixed the scope of `ede-core` (no `Config`; only SQLite). The rest is decided by Claude.

- **New safeguards** (they replace those of 8.1.1, which clashed with the laptop): `Ctrl+Alt+Shift+F1..F12` switch console, `Ctrl+Alt+Shift+Backspace` leaves, `Super` + left button moves and `Super` + right button resizes. They stay fixed in the code and active even if the database defines others.
- **`ede-core` with SQLite only:** the new layer (`edelib/Db.h`) neither imports nor reads `.conf` files nor uses `edelib::Config`. `Config` is not touched in 8.1.2 because removing it breaks every program; it is retired when the last one is migrated, and then no trace is left. Until then `main` stays as it is.
- **Initial database:** the source is plain SQL files in `ede-core/data/` (schema and default values, with `PRAGMA user_version`); when building/packaging, `sqlite3` generates the package's read-only database. The user's is created empty with the same schema at the first change; queries see both with `ATTACH` (the user's wins).
- **Minimal schema:** `settings(key, value)` and `bindings(combo, action, arg)`; keyboard keys `keyboard.layout`, `keyboard.variant`, `keyboard.options`, `keyboard.repeat_rate` and `keyboard.repeat_delay`. The text tables arrive when a program needs them.
- **Applier:** `ede-compositor-apply`, in `ede-core` (it is the one that talks to SQLite), reads the database, sends `set`/`bind`/`ready` through the IPC socket (section 6) and ends. The compositor launches it with `--applier PATH`; `--ready-timeout S` sets the wait (safeguard: 5 s).
- **IPC:** the line parser is a separate module (`ipc_parse.c`, with no wlroots dependencies) so that a libFuzzer fuzzer and ASan/UBSan tests can be run on it.
- **CI of `ede-core`:** needs `libsqlite3-dev` (Debian 13 brings 3.46; enough).
- **Branches:** `claude/8.1.2` came from `main` in `ede-core`, `ede` and `ede-compositor` and was merged into `main` (no `next` branch was created, see section 4).
- **Done in 8.1.2 (2026-12-16):** `edelib::Db` and `ede-db-build` (`ede-core` 3.2.0); `ede-compositor-apply` (`ede-core`); IPC with a separate parser and a fuzzing test (fixed seed in `ctest`; the libFuzzer target, `-DEDE_FUZZ=ON`, could not be tested: the VM `ede-sid` has no libFuzzer runtime); commands `set` (keyboard: layout, variant, options, repeat), `bind`/`unbind` (keys and buttons; actions `switch-vt`, `exit`, `exec`, `move-window`, `resize-window`) and `ready`; the compositor starts without input until `ready` or until `--ready-timeout` (5 s). The `ctest` tests pass in Release, with ASan/UBSan, with `gcc -fanalyzer -Werror` and with clang-tidy (which now checks every `.c` in CI).
- **A keyboard `set` that does not compile** keeps the previous map and keeps the value: layout and variant arrive one by one, so the applier tolerates the error of the first of a pair that is only valid together.
- **Pending from 8.1.2:** that `Db` validates references between the package's and the user's database when the package is built (section 3); run the complete `run_tests` of `ede-core` (the VM `ede-sid` has no patched FLTK).

## 13. Technical decisions of 8.1.3 (2026-12-16)

Jose left the order and scope to Claude ("choose the most suitable solution"). Order: first the compositor, tested headless; then migrate `ede-panel`, `ede-desktop` and `ede-desktop-conf` to `Db`; at the end, the whole desktop on the compositor. Branches `claude/8.1.3` stacked on `claude/8.1.2` (which was not yet merged).

- **Outputs:** any number, with hot plug and unplug; a new output is placed to the right of those that exist and with its preferred mode. Until `output-management` exists (section 7) there is no more configuration of position or mode.
- **Scale:** integer (1–4) per output, `set output.NAME.scale N`; it is kept even if the output does not exist yet (hotplug) and applied when it appears. Fractional scale arrives in 8.1.6. The applier now sends the `keyboard.*` and `output.*` keys. IPC keys allow capital letters because of the output name (`output.eDP-1.scale`).
- **wlr-layer-shell** (version 4): stacking order background, bottom, windows, top, layer popups, overlay. wlroots does not ship the protocol header: the XML (wlr-protocols, MIT) is in `protocols/` and CMake generates the header with `wayland-scanner` (CI needs `libwayland-bin` and `wayland-protocols`). Exclusive zones, anchors and margins with wlroots' scene helper. A surface with no output goes to the output of the cursor; if its output is unplugged it is closed (`closed`) and the client decides.
- **Keyboard of layers:** an `exclusive` surface in the top or overlay layers takes the keyboard until it unmaps; an `on_demand` one receives it on click; while an exclusive one has it, clicking a window does not take it away. Not tested automatically (the headless backend has no keyboard): checked in the VM.
- **Keyboard on click in every layer (2026-12-21):** until now only the top and overlay layers got it, so the desktop (background, `on_demand`) never had the keyboard and F2 and Delete did nothing. An exclusive layer still keeps it.
- **Layer popups** (the menus of the panel and of the background): they live in a tree above the windows so that a menu opened from the desktop is not covered; they are limited to the output of their layer.
- **Windows:** a new window opens in what the panels leave free of the output where the cursor is (the real placement belongs to 8.1.4). Those of an output that disappears pass to the first one.
- **xdg-output** always on (the panel and `grim` ask for it); screencopy stayed only with `--test-protocols` (changed on 2026-12-23, see section 7).
- **Headless tests:** IPC commands `output-add` and `output-remove NAME`, only with `--test-protocols` and the headless backend. The `layers` test puts two outputs with a panel with an exclusive zone and a popup on each, looks at the pixels with `grim`, checks the placement of a window and a scale change, makes **100 cycles** of an output appearing and disappearing with the panel running and 20 removals with the popup open; in Release and with ASan/UBSan.
- **Fault found:** a commit that only brought a buffer made the compositor reconfigure the surface, and the client answered with another commit, endlessly (about a thousand configures per second). Now it is only rearranged on the first commit and on those that change the state.
- **Unavoidable protocol race:** a client that asks a layer for a popup that the compositor has already closed is left with a popup without a parent and wlroots disconnects it; it is not EDE's fault. The test client only opens popups on outputs that will not be removed, or removes the output after seeing it.
- **Checked on 2026-12-16 (VM `ede-sid`, headless compositor with `--test-protocols` and `vinput` as virtual mouse and keyboard; wlroots supports the virtual keyboard, so the keyboard of the layers can be tested automatically):**
  - Whole desktop: `ede-desktop` with background and icon, `ede-panel` with all its applets (the taskbar one warns that `wlr-foreign-toplevel-management` is missing: it belongs to 8.1.5).
  - Desktop menu (right click), start menu and volume popup: they open in their place and **close on a click outside**.
  - Keyboard: a click on the panel's field (an `on_demand` layer) and what is typed arrives. After clicking the background (a layer without keyboard) the panel **keeps** the keyboard; that is what we decided for `on_demand`, to be reviewed with 8.1.5.
  - Dragging an icon saves `icons.pos.NAME.x/.y` in the user's database; OK in `ede-desktop-conf` saves `desktop.*` and `icons.*` and the desktop reacts at once.
  - The start menu comes out empty if the environment has no `XDG_CONFIG_DIRS` (with the prefix) and `XDG_MENU_PREFIX=ede-`; the session (`ede-session`) sets them, not the compositor.
  - `edelib-db` passes with the new default values.
- **Pending after 8.1.3 (it does not block it):** test the VT switch with the desktop on the real screen; migrate to `Db` the applets, `ede-session` and the rest of the programs that still use `.conf` (as they are needed, section 8); OK saves all the keys, not only the changed ones.

## 14. Technical decisions of 8.1.4 (2026-12-16)

Jose asked to complete the section and test it at the end. Branch `claude/8.1.4` in `ede-compositor`, `ede-core` and `ede`, on `main` (which already has 8.1.2 and 8.1.3).

- **Server-side decorations** with `xdg-decoration`: the compositor always answers "server side". Whoever does not use the protocol draws its own frame and gets none. They are drawn in `decor.c`: the title bar is **a single ARGB buffer** made with pixman and fcft (title cut by width, minimize, maximize and close buttons on the right); the other three sides are scene rectangles. Nothing of the geometry is stored apart: drawing and click detection come from the same arithmetic.
- **Configuration** (`set` through the IPC, default values in `ede-core/data/defaults.sql`, the applier sends them): `decoration.title_height` (16–64), `decoration.border_width` (1–16), `decoration.font` (an fcft name), `decoration.active_bg/active_fg/inactive_bg/inactive_fg` (`#rrggbb`), `window.placement` (`cascade` or `center`), `window.double_click_ms` (100–2000). In the code only safeguards with the same values remain.
- **New keyboard actions:** `close-window`, `maximize-window` (toggles), `minimize-window`, `restore-window`. Default shortcuts: Alt+F4, Alt+F10, Alt+F9, Alt+Shift+F9.
- **Mouse:** buttons (a click counts if it is released over the same button), dragging the bar moves, double click maximizes and restores, the borders (and corners, longer than the border) resize with the cursor of each border, and everything respects the client's minimum and maximum size. A click on the frame never reaches the client. Super+left/right button stays as a safeguard for windows without a frame.
- **Special windows:** a fixed-size window (minimum = maximum) has no maximize button and no borders; a dialog (with a parent) has only the close button and opens centred on its parent. This settles what had been checked in labwc#1294 (`size_range` did not prevent maximizing): here the compositor decides.
- **Maximize and full screen:** maximized takes what the panels leave free (no side borders, with the title bar); it follows the panels if they change. Full screen covers the whole output, **above the top layer** (a tree of its own between top and the layer popups), without a frame. A window that asks to start maximized or in full screen gets it when it is shown. On return the saved size and position are restored.
- **Minimize:** hides the node and passes the keyboard to the next one. Without a taskbar (8.1.5) it is only recovered with `restore-window`; `ede-panel` will do it with foreign-toplevel.
- **Placement:** cascade from the corner of the free area (step = bar height; it returns to the start when it does not fit) or centred; if the window does not fit it is asked for the size of the free area.
- **Step correction:** the origin of the tree of an xdg window is the corner of its geometry (not of its surface); tinywl's code added `geometry.x` once too many. Now everything comes from `view_client_box`.
- **The keyboard no longer decides which one is active:** the active window is stored apart, so the frame changes colour also without a keyboard.
- **Tests:** `tests/windows.sh` (with `vinput`; skipped without it) passes in Release and with ASan/UBSan; `layers` changes only because foot now has a frame (its window opens at 4,54). `clang-tidy` and `-fanalyzer` with no warnings. CI: `libfcft-dev` and `libpixman-1-dev` added.
- **Not done (on purpose):** fractional scale of the frames (they are drawn at scale 1 and wlroots enlarges them; 8.1.6), window menu with right click, moving a maximized window by dragging it, highlighting the button under the cursor, a shortcut to cycle windows (8.1.5, Super+Tab), foreign-toplevel (8.1.5).
- **Pending on the real screen (VM `ede-sid`):** the look with the system font, FLTK and foot with a server-side frame, VT switch with windows. The real-screen findings of 2026-12-17 are in `STATUS.md`.

## 15. Findings of 2026-12-17 and ideas not scheduled

- **wlroots 0.19 and later destroy every connected output when the session is paused** (a console switch). Verified in the source: `backend/drm/backend.c`, `handle_session_active`, calls `wlr_output_destroy` on each connected connector when `session->active` becomes false, and the `wl_output` global goes with it; the same code is in 0.19.0, 0.19.3 and 0.20.2, while 0.18.2 and 0.18.3 only return. Debian 13's labwc 0.8.3 builds against wlroots 0.18, so there the output never went away on a console switch. With wlroots 0.20 every Wayland client sees the `wl_output` global removed and, after the switch, a new one. `ede-compositor` only reacts (it closes the layer surfaces of the output, and the panel and the desktop reopen); neither tinywl nor labwc does anything special about it. Consequence: toolkits must survive the loss of their only output. Upstream FLTK deletes every window on a removed output (marked `TODO to be tested` in its source); `ede-fltk` patch 0006 keeps the windows. foot is not affected.
- **Idea, not scheduled: a fallback output.** Keep a virtual (headless) output while no real output exists, so that clients never see "no output": the panel and the desktop would not have their layer surfaces closed and reopened, and windows would not be moved. labwc has an opt-in version (`LABWC_FALLBACK_OUTPUT`, a headless output created when the layout becomes empty). Tested on 2026-12-17 with labwc 0.20.3: it does **not** save an unpatched FLTK application, because the real output (and its global) is destroyed before the fallback exists; so it is not a substitute for patch 0006. Open questions before doing it: what clients draw to while paused (nothing is shown), how to place and size it, what the layer clients should do when the real output returns (move to it) and how to test it. Judged out of proportion for now.
- **Idea, not scheduled:** a key action `fullscreen-window` (toggle), so that F11 or another key works for any window; foot 1.28 has no default shortcut for full screen, and other applications handle F11 themselves.

## 16. Technical decisions of 8.1.5 (2026-12-17)

Branch `claude/8.1.5` in `ede-compositor`, `ede-core` (default bindings) and `ede`, from `main`. Claude decided the technical side (Jose's rule).

- **Workspaces:** four (`WORKSPACE_COUNT`), the same for every output: one is shown at a time and a window belongs to one. A window of another workspace has its scene node disabled; it stays in the list of windows, so focus order and the taskbar are not touched. **Minimized and "on another workspace" are separate states:** a window is visible when it is mapped, not minimized and on the shown workspace (`view_visible`). A new window opens on the shown workspace; a dialog goes with its parent. The window that had the keyboard hands it to the most recent one of the new workspace (or nobody). Moving a window to another workspace leaves the user where they are.
- **Key actions:** `workspace N`, `move-to-workspace N` (1 to 4), `next-workspace`, `prev-workspace` (they do not wrap), `cycle-window`. Defaults in `ede-core/data/defaults.sql`: Super+Tab and Alt+Tab, Ctrl+Alt+Left/Right, Ctrl+Alt+1..4 (change), Super+Alt+1..4 (move the window). Digits with Shift are avoided: Shift turns the key into another keysym.
- **Super+Tab is a rotation, not a switcher:** each press brings the window **least** recently used on this workspace to the front, so repeated presses reach every window and the cycle closes after a full turn. There is no overlay and no waiting for the modifier to be released. A real Alt+Tab switcher (a list drawn while the modifier is held, Shift to go back) is left for later if Jose wants it.
- **foreign-toplevel (`foreign.c`):** `wlr-foreign-toplevel-management` v3 (the XML is in `protocols/`, MIT, only for the test client; wlroots ships the server). **Only the windows of the workspace shown are listed** (Jose, 2026-12-17, as in Cinnamon): a window that is not shown loses its handle (the taskbar sees it `closed`) and gets a new one when its workspace comes back. `window.taskbar_all_workspaces 1` (default `0`, in `defaults.sql`) lists all of them; with it on, activating a window of another workspace from the taskbar brings its workspace. Every listed window has a handle with title, application id and the four states (maximized, minimized, activated, full screen). Requests: **activate** brings the window to the user (its workspace is shown, it is un-minimized, it gets the keyboard), minimize, maximize, full screen and close. A client that wants all the workspaces at once (a future switcher) needs that setting. Output enter/leave are not sent (the taskbar applet ignores them); `set_rectangle` is ignored.
- **ext-workspace (`workspace.c`):** one group with all the outputs and four workspaces (id and name `1`..`4`, coordinate = index, capability *activate* only); a request to activate switches. Create, remove, assign and deactivate are ignored: the number is fixed.
- **Minimize from a window of another workspace** or un-minimize of it does not touch the keyboard. Restoring with `restore-window` brings back the last window minimized **on the shown workspace**.
- **Test:** `tests/workspaces.sh` with `tests/shell_client.c` (a client that acts as taskbar and pager and takes commands on its standard input) and `vinput`; pixels with `grim`. Release and ASan/UBSan, clang-tidy and `gcc -fanalyzer` clean.
- **Workspace notice (added 2026-12-20, after Jose missed it):** the labwc session showed the name of the workspace in the middle of the screen on a switch; `ede-compositor` did not, so the notice was lost when the session changed to it (no branch removed it). Now `workspace.c` draws it: a box with one line, the name of the workspace, in the colours and font of the active title bar at twice the title size (`decor_label` in `decor.c`), centred on every output, above panels and full screen windows and below the lock screen; not shown while locked. It goes away after `workspace.notice_ms` (0 to 10000, default 1000, 0 turns it off). The names are `workspace.N.name` (N 1 to 4, UTF-8, 1 to 63 bytes); the pager gets them as the ext-workspace name (the id stays `1`..`4`). Defaults in `defaults.sql`: `Workspace 1` .. `Workspace 4` (the safeguard without the applier is the number alone).
- **Not done:** the panel's own checks of the pager and taskbar applets on the real screen; a workspace per output; windows on all workspaces (out of the plan, section 5); the `on_demand` keyboard decision of 8.1.3 (the panel keeps the keyboard after a click on the background) was **not** changed: nothing in 8.1.5 needed it.

## 17. Technical decisions of 8.1.6 (2026-12-17)

Branch `claude/8.1.6` in `ede-compositor` and `ede`. Claude decided the technical side (Jose's rule). Work was done in four steps, each with its commit; they are listed in the order they were built, not in order of importance.

- **Clipboard and the small protocols (`protocols.c`).** `data-device` already existed; it is now tested (text from one window to another). Added `primary-selection-v1` (middle-click paste; the compositor only hands the source to the seat), `viewporter` (wlroots' scene applies it), `cursor-shape-v1` (accepted only from the client that has the pointer and not during a move or resize) and `xdg-activation-v1`. **Activation policy:** a request is honoured only if its token was made with a seat and a surface and the serial still validates for that client (`wlr_seat_client_validate_event_serial`); anything else is ignored with a debug line. That stops focus stealing; a launcher that wants to hand a token to the program it starts (`XDG_ACTIVATION_TOKEN`) is not supported yet because nothing creates tokens in the compositor. Honoured means `view_activate`: the workspace is shown, the window is un-minimized and gets the keyboard.
- **Fractional scale.** `output.NAME.scale` accepts `1` to `4` with decimals (`1.25`, `1.5`); the value is rounded to a multiple of 1/120, which is all `wp-fractional-scale-v1` can say, so what the output uses is what the clients are told. Bad values (`0.5`, `4.5`, `1..5`, text, negative) are refused. `wp_fractional_scale_manager_v1` is created and the scene sends the preferred scale of the output a surface is on. **Window frames:** the title bar is drawn at the real pixel size (logical size times the scale of the output under the window) and shown with a logical destination size, so it is sharp at any scale. Where the buttons are comes from the logical size, exactly as in hit testing, and is only multiplied afterwards, so what is drawn is what is clicked. The font is the configured face at `96 dpi x scale` (one font per scale in use, at most four, loaded when first needed). A frame is redrawn when the scale of its output changes, when the layout changes and while it is dragged across outputs. The three side borders are scene rectangles in logical size and need nothing. The panel and the desktop (layer surfaces) get the scale through the same protocol; FLTK ignores it until its fractional-scale support lands, and then draws at the integer scale it knows (that is how it was in 8.1.3).
- **Idle and power (`idle.c`).** `ext-idle-notify-v1`: every key, motion, button and axis event is activity. `idle-inhibit-v1`: an inhibitor holds idle off while its surface can be seen (a window on the shown workspace, not minimized; any other surface while mapped); it is recomputed when a window is shown, hidden, minimized, moved to another workspace or goes away, and when an inhibitor is created or destroyed. `wlr-output-power-management-v1`: `set_mode` turns the output off or on with a state commit; input does **not** wake an output by itself (the idle daemon does it on `resumed`, as with `wlopm`). The server header of this protocol is made from `protocols/wlr-output-power-management-unstable-v1.xml` (wlr-protocols, MIT, copied: Debian has no package for it).
- **Session lock (`lock.c`).** `ext-session-lock-v1`. A lock request starts *locking*: a black rectangle covers the whole layout (so an output the locker has not covered yet shows nothing), the surfaces of the locker go in a tree above everything (the full-screen tree and the overlay layer included), input goes to them only, and `locked` is sent when **every output shows a mapped surface of the locker** (at once if there is no output). While locked: no key binding runs (the safeguards, console switch and leave, still do: they are the way out of a broken locker), `view_focus` does nothing, the pointer sees only the locker's surfaces, and a click never reaches a window or a frame. A lock request ends every grab (menus close, drags end) and the locker gets the keyboard past grabs; a layer surface cannot take it while locked (2026-12-24: an idle lock with a menu open left the password unreachable). A second lock request while locked is refused (`finished`). **If the locker dies without unlocking the session stays locked** (black, no keyboard), as the protocol demands; a new locker can take it over (`LOCK_ORPHAN`) and unlock. On unlock the window that had the keyboard gets it back. Hotplug while locked: the rectangle follows the layout; the locker is expected to cover the new output (the compositor does not send `locked` again).
- **Test:** `tests/session.sh` with the client `tests/session_client.c` (one client, one job per process: copy, paste, primary copy and paste, lock, idle, inhibit, power, scale), `vinput` and `grim`. It checks the globals, text passing in both selections, `idled` after the timeout and `resumed` on a mouse move, that a visible inhibitor holds idle off and releasing it brings idle back, output off and on, the lock (red surface of the right size on screen, windows hidden, a binding does **not** run, a second lock refused, the screen black after the locker is killed, a new locker unlocks, the window comes back, bindings run again) and the fractional scale (preferred scale 120 and then 180, title bar 24 rows and then 36 rows in the screenshot). Release and ASan/UBSan, `clang-tidy` and `gcc -fanalyzer` clean; the other nine tests unchanged.
- **Not done, on purpose:** a lock timeout (`locked` waits for the locker); waking an output on input; `xdg-activation` tokens created by the compositor for launchers; a keyboard shortcut to lock (nothing to bind it to until `ede-screen-lock` is moved from `swaylock` to `ext-session-lock`, which `swaylock` already uses: it should work as it is); `wp-cursor-shape` for tablets; the panel and the desktop drawing at a fractional scale (FLTK).
- **Pending on the real screen (VM `ede-sid`):** see the list in `ede-compositor/CLAUDE.md`, section Tests. The VM display has no output at a fractional scale to look at unless `output.Virtual-1.scale 1.5` is set by hand with the IPC.

## 18. Technical decisions of 8.1.7 (2026-12-17)

Branches `claude/8.1.7` in `ede-compositor`, `ede-core`, `ede-session`, `ede-screen-lock`, `ede-shutdown`, `ede-keyboard-conf`, `ede-applet-keyboard-layout`, `ede-appearance`, `ede-desktop`, `ede-panel` (no change yet) and `ede`; two new repositories, `ede-input-conf` and `ede-shortcuts-conf` (created on GitHub by Jose; all of it merged into `main`). Jose's instruction: do the whole of 8.1.7 and test it afterwards, so **nothing here has been tried on the real screen yet**; what was tried is headless (compositor on the headless backend, screenshots with `grim`, input with `vinput`) and unit tests. The 8.1.6 list is still pending on the real screen as well.

**Order of the sub-phases (chosen by Claude, built in this order):**
1. *System keyboard* and `edelib::CompositorSession` (the base of the rest).
2. *Pointer and cursor* in the compositor (`pointer.*`, `touchpad.*`, `cursor.*`).
3. *Session*: `startede-compositor`, `ede-session-autostart`, logout through the compositor.
4. *Lock and idle*: `ede-output-power`, Super+L.
5. *Carried-over faults*: popups of the panel, overlapping desktop icons.
6. *Dialogs* that labwc-tweaks used to cover (section 9): `ede-input-conf`, `ede-shortcuts-conf`, window frames in `ede-appearance`.
7. *Package*: `tools/make-deb.sh`.

- **System keyboard (`06`, point 17).** The cause was in the package database: `keyboard.layout=us` was a default, so the applier always sent `us`. Layout, variant and options have **no default** any more. `ede-compositor-apply` sends the user's value if there is one, else the system keyboard (`edelib::system_keyboard()`: `/etc/default/keyboard`, which is what `localectl` writes on Debian, Ubuntu and Mint; the `XKB_DEFAULT_*` variables as a fallback). Nothing is copied into the user's database, so a later change of the system keyboard is followed. `session_keyboard_layout()` (used by the panel flag) reads the same: in a compositor session the database value, else the system keyboard. `ede-keyboard-conf` saves `keyboard.layout` (and clears the variant) and sends it to the running compositor; under labwc it still writes labwc's `environment`.
- **`edelib::CompositorSession` (ede-core 3.3.0, `edelib/CompositorSession.h`).** `compositor_session()` (the IPC socket answers), `compositor_command(line)` (one line, 3 s, control characters refused), `compositor_setting(key)` (user, package, then the system keyboard for the three keyboard keys), `compositor_setting_set(key, value)` (saved in the user's database and sent with `set`), `compositor_binding_set()` and `compositor_binding_remove()` (the compositor first, so a combo or action it refuses is not saved). It uses the same socket and framing as the applier; `LabwcSession.h` stays for the labwc session. The version moved from 3.2 to 3.3: the dependents ask for `ede-core 3.3`.
- **Pointer and cursor (`src/pointer.c`).** libinput settings per kind of device: mice (`pointer.*`) and touchpads (`touchpad.*`, recognised because libinput reports a tap finger count): `natural_scroll`, `left_handed`, `accel_speed` (-1..1), `accel_profile` (`flat`|`adaptive`), and for touchpads `tap` and `disable_while_typing`. A device keeps libinput's defaults until a key arrives; a setting is applied to every device that exists and to those plugged later. The cursor: `cursor.theme` (a plain name) and `cursor.size` (8..128) rebuild the xcursor manager, reload the scales of the outputs, and export `XCURSOR_THEME`/`XCURSOR_SIZE` for the programs started afterwards (programs already running keep theirs: the protocol has no way to change it). `defaults.sql` turns tap-to-click on; the rest is libinput's. Not tested without a real device: the headless backend has no libinput device, so only the parser and the ranges are in the `ipc` test.
- **Session.** `startede-compositor` (in `ede-session`): environment as `startede-labwc` (prefix, `XDG_CURRENT_DESKTOP=EDE`, `FLTK_BACKEND=wayland`, `WLR_RENDERER=pixman` in a VM, no `DISPLAY`), a session bus with `dbus-run-session` if there is none, the compositor's log in `~/.local/state/ede/compositor.log`, then `exec ede-compositor --applier ede-compositor-apply -- ede-session-autostart`. The keyboard no longer comes from the shell: the compositor reads the database (and the system keyboard). `ede-session-autostart` starts a polkit agent if the system has one and none is running, then the desktop, the panel, the notification daemon, `ede-idle` and `ede-autostart`; labwc's `autostart` now just runs it. Two entries in `wayland-sessions`: *EDE* (compositor) and *EDE (labwc)*. Log out: `ede-shutdown` sends `exit` through the IPC when there is a compositor session, SIGTERM to `LABWC_PID` otherwise. Tested end to end headless (compositor, applier, desktop, panel, notifications). Not done: a polkit agent of our own (the VM has none installed; the Debian package recommends none yet).
- **Lock and idle.** The lock stays `swaylock` (it speaks `ext-session-lock`, which the compositor implements); the shortcut is **Super+L** (default binding `exec ede-screen-lock`). `wlopm` is replaced by `ede-output-power` (`--off`, `--on`, `--list`, one output or all; a C client of `wlr-output-power-management`, in `ede-screen-lock`), which `ede-idle` calls from `swayidle` (`timeout N 'ede-output-power --off' resume 'ede-output-power --on'`); `swayidle` already speaks `ext-idle-notify`. Waking by input is still the idle daemon's job (`resume`), as decided in section 17.
- **Popups of layer surfaces.** The start menu covered its own button: its popup was unconstrained against the whole output, so a menu that did not fit under the bottom panel was slid only to the screen edge, over the panel. The box is now the usable area of the output (what the panels leave free; the whole output if nothing is left). The `layers` test has a bottom panel whose popup is asked for under it (it ended at y -10 before, now above the panel at -40). The volume popup is placed above its applet and slides the same way, so no common function in the panel SDK was needed; the client must give the positioner a slide adjustment (FLTK does).
- **Desktop icons that overlap.** `Desktop::place_free()`: the wanted place if it is free, else the free cell of the `arrange_icons()` grid nearest to it. Used for a new icon with no saved position and for dropped icons. A saved position is respected as it is on loading.
- **Dialogs instead of labwc-tweaks.** `ede-input-conf` (mouse, touchpad, cursor), `ede-shortcuts-conf` (the bindings table: list, add or change, remove; keys written as text because pressing them would run the existing binding; no "restore default" yet) and a "Window frames" group in `ede-appearance` (title bar and text colours of the active and inactive window, title bar height). All of them save through `CompositorSession` and apply at once; outside the EDE compositor they say so (or hide the group) and leave the tool of the other compositor to do it.
- **Package (`tools/make-deb.sh`).** It builds the repositories of `repos.txt` and `repos-next.txt` with `build-all.sh` and the prefix `/opt/ede`, so the database path, the RPATH and the paths in the scripts are right by construction. To build without root and without touching the system the script runs the build in a user and mount namespace where `/opt` is an empty tmpfs (`unshare --user --map-root-user --mount`), and copies `/opt/ede` into the package. The patched FLTK is built in that run and installed in `/opt/ede/lib` (decision of 2026-12-11). Dependencies: `dpkg-shlibdeps` plus `polkitd` and `xkb-data`; recommends `foot | xterm`, `papirus-icon-theme`, `swaylock`, `swayidle`, a session bus and sound tools; suggests `labwc` and `xwayland`. The package is for Debian sid (wlroots 0.20); entries of `wayland-sessions` and `/usr/bin` links for the two start scripts. `build-ede.sh` stays only for `--list-deps` (without `wlopm`).
- **Not done, on purpose:** Super opening the start menu with any focus (section 5; still planned); a lock timeout; polkit agent of our own; keyboard variant and options in `ede-keyboard-conf`; touchpad gestures and scroll methods; per-device settings (all mice share one set); restoring a default binding; Xwayland (the compositor has none: X11 programs do not run on it yet); a fallback output when the last one goes (section 15).
- **Pending on the real screen:** the list at the end of the Tests section of `ede-compositor/CLAUDE.md` (it adds the 8.1.7 items to the 8.1.6 ones).

## 19. The Super key and the start menu (2026-12-21)

- A binding of a Super key alone (`Super_L`, `Super_R`) runs at the **release**, and only if no key, button or wheel step came in between, so `Super+L` and the Super+mouse safeguards are untouched. The client gets the press and the release as usual.
- New action `layer-menu NAMESPACE PROGRAM...`: the layer surface with that namespace borrows the keyboard, then the program runs; the keyboard goes back to the window when the last popup of the surface closes. The default is `ede-panel ede-panel --start-menu` (it sends the panel a foreign callback). A program could not do this alone: it has no input serial, and its layer surface does not have the keyboard while a window is focused.
- Dialogs are restacked above their parent when the parent is focused.
- `xdg-dialog-v1`: a window with a modal dialog does not take the focus, the dialog does (FLTK declares it with patch `0008`). Dialogs that are not modal leave the parent usable.
