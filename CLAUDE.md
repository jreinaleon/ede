# ede-compositor

The EDE Wayland compositor on top of wlroots 0.20, written in **C23** (GPL-2+). Plan, phases and decisions: `ede/docs/08-compositor.md`. Common rules: `ede/docs/00-directrices.md`. Everything that goes to GitHub is in English (documents, code, comments, commits); the only exception is the translations of the desktop and the compositor. The single restart point of the project is in `ede/docs/STATUS.md`.

## Status

State on 2026-12-17. Phases 8.1.0 to 8.1.4 are merged into `main` on GitHub. "Real screen" means the VM `ede-sid` (VirtualBox, `vmwgfx`, no 3D, `WLR_RENDERER=pixman`).

- **8.1.0** (merged): backend, renderer, allocator and scene open; CI.
- **8.1.1** (merged): `tinywl` rewritten in C23: xdg-shell windows and popups, click focus (focus goes to the next window when one closes), move and resize, console switch and exit, headless and nested. Only safeguards, nothing configurable. Real screen (2026-12-16): cursor, typing in foot, move by dragging the title bar, console switch and exit with Ctrl+Alt+Backspace work. Alt+drag cannot be tested (the host keeps it). `Failed to disable CRTC` appears in the log on each console switch (vmwgfx): harmless so far, to watch on real hardware.
- **8.1.2** (merged; decisions in section 12 of `ede/docs/08-compositor.md`): IPC socket, parser with fuzz smoke test, configurable keyboard settings and bindings, startup with `ready`. The SQLite layer (`edelib::Db`) and the applier `ede-compositor-apply` are in `ede-core`. Real screen (2026-12-16, by Jose): layout from the database, a database binding and exit.
- **8.1.3** (merged; section 13): outputs with hotplug, integer scale per output, wlr-layer-shell (four layers, exclusive zones, keyboard interactivity, popups of layer surfaces), xdg-output, windows open below the panels. Real screen (2026-12-16): the EDE desktop and panel with applets run on it, menus close on a click outside, layer keyboard works, dragging icons and OK in the dialogs save to `Db`.
- **8.1.4** (merged; section 14): window management: server-side frames through xdg-decoration (title bar with title, minimize, maximize and close buttons, borders to resize by), maximize, full screen, minimize, double click on the title bar, placement (cascade or centre, dialogs on their parent), keyboard actions. Headless: `windows` passes. **Real screen (2026-12-17): tested and accepted by Jose.** Frames, move, resize, maximize, minimize, fixed-size and dialog windows and the console switch with windows open work. Findings, all handled:
  - Panel as tall as the screen after a console switch: fixed by `claude/layer-invalid-size` (protocol error `invalid_size` for a size of 0 on an axis not anchored to both edges) and `ede-panel` `claude/panel-no-output`; passed on the real screen.
  - Windows of FLTK applications disappeared after a console switch: wlroots 0.19+ destroys the outputs when the session is paused and upstream FLTK deletes the windows of a removed output. The compositor is unchanged; fixed by patch 0006 of `ede-fltk`; passed on the real screen.
  - F11 in foot does nothing by default (add `fullscreen=F11` to `foot.ini`); the shifted window after F11 was never reproduced (`claude/8.1.4-debug` logs it with `--debug`).
  - Known problems, not compositor faults (details in `ede/docs/STATUS.md`): a stale blue line under a moving window in the VM display only; a dotted white box once after maximizing (probably the `ede-desktop` rubber band); `bash` repeats its prompt while a border is dragged (sending one size at a time was tried and made it worse; dropped).
- **8.1.5** (branch `claude/8.1.5`, not merged; section 16 of `08-compositor.md`): four workspaces (a window belongs to one; the others' windows are hidden), `wlr-foreign-toplevel-management` for the taskbar (list, activate, minimize, maximize, full screen, close), `ext-workspace-v1` for the pager (activate), and the actions below. Headless: `workspaces` passes (also with ASan/UBSan). **Real screen (2026-12-17): tested and accepted by Jose.**
- **Next:** 8.1.6 (lock, idle, copy and paste, fractional scale) once 8.1.5 is merged.

Files: `src/foreign.c` (foreign-toplevel), `src/workspace.c` (ext-workspace; the switching itself is in `view.c`), `src/main.c` (options, startup, teardown), `src/output.c`, `src/view.c` (windows), `src/input.c` (keyboard, pointer, cursor, seat, safeguard keys, running bindings), `src/ipc.c` (socket in the event loop), `src/ipc_parse.c` (line framing, command parser, `exec` word splitter: pure C, fuzzed), `src/config.c` (`set`, `bind`, `unbind`, key combinations, keymap), `src/spawn.c`, `src/layer.c` (wlr-layer-shell: arrangement, keyboard, popups), `src/decor.c` (window frames: title bar buffer drawn with pixman and fcft, hit testing), `src/view.c` also holds maximize, full screen, minimize, placement and the clicks on frames, `src/server.h`. `protocols/` has the XML of wlr-layer-shell (wlroots does not ship its header: CMake makes it with `wayland-scanner`, so the build needs `libwayland-bin`).

### Safeguards (hard-coded on purpose; they work with no configuration and are not replaced by it)

- `Ctrl+Alt+Shift+F1..F12`: switch console (real session only; pressed once, never repeated). `Ctrl+Alt+Shift+Backspace`: leave. They carry Shift so they do not clash with a host that keeps Ctrl+Alt+Fn. A key the compositor consumed does not send its release to the client.
- `Super` + left button drag: move the window; `Super` + right button drag: resize from the nearest corner.
- Basic keymap (`XKB_DEFAULT_*` or `us`), repeat 25/600, cursor 24 px, preferred mode of each output, wait for `ready` 5 s.

### Command line

`ede-compositor [--init-only] [--debug] [--test-protocols] [--timeout SECONDS] [--applier PROGRAM] [--ready-timeout SECONDS] [-- PROGRAM [ARGS...]]`. The program after `--` (the desktop) is started with `execvp` (no shell) when the input turns on, with `WAYLAND_DISPLAY` set. With `--applier` the compositor starts without input (black screen, nothing reaches the clients; the safeguard keys work), runs the applier and waits for `ready` (or `--ready-timeout`, default 5 s: then it goes on with the safeguards); without it, or if the IPC socket cannot be made, input turns on at once. `--timeout` ends the session by itself. `--test-protocols` enables virtual-keyboard, virtual-pointer, screencopy and xdg-output (what `vinput` and `grim` need); **without it no client can inject input or take screenshots**.

### IPC (`ipc.c`, `ipc_parse.c`, `config.c`)

Socket `$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`, mode 0600, same user only (`SO_PEERCRED`), at most 8 clients, lines of at most 1024 bytes (longer ones are dropped whole and answered `error line too long`). One reply per line: `ok` or `error REASON`. Commands:

- `set KEY [VALUE]`: `keyboard.layout`, `keyboard.variant`, `keyboard.options`, `keyboard.repeat_rate` (0-200), `keyboard.repeat_delay` (1-10000). Any other key is `error unknown key`. If the keymap does not compile the previous one stays (the value is kept: a layout and its variant arrive one by one, so the applier must tolerate that error on the first of them).
- `bind COMBO ACTION [ARG]` / `unbind COMBO`: COMBO is modifiers (`Ctrl`, `Alt`, `Shift`, `Super`) and a keysym name or `Button1`/`2`/`3`/`8`/`9`, joined by `+`. Actions: `switch-vt N`, `exit`, `exec LINE` (words split by spaces, `"..."`/`'...'` group, no shell and no expansions) for keys; `move-window`, `resize-window` for buttons. Same combo replaces; at most 128 bindings.
- `set decoration.title_height N` (16-64), `decoration.border_width N` (1-16), `decoration.font NAME` (fcft name, e.g. `sans:size=10`), `decoration.active_bg|active_fg|inactive_bg|inactive_fg #rrggbb`, `window.placement cascade|center`, `window.double_click_ms N` (100-2000), `window.taskbar_all_workspaces 0|1` (0: the taskbar lists only the windows of the workspace shown; 1: all of them). A frame is drawn only for windows that use xdg-decoration (the compositor always answers server-side); the others draw their own.
- Key actions for windows: `close-window`, `maximize-window` (toggle), `minimize-window`, `restore-window` (the last window minimized on the workspace shown).
- Workspaces: `workspace N` and `move-to-workspace N` (N is 1 to 4), `next-workspace`, `prev-workspace` (they do not wrap), `cycle-window` (the window least recently used on this workspace comes to the front; pressing it again goes on to the next one). The default bindings (Super+Tab and Alt+Tab, Ctrl+Alt+Left/Right and Ctrl+Alt+1..4, Super+Alt+1..4) are in `ede-core/data/defaults.sql`.
- `set output.NAME.scale N` (1-4; NAME as in `wl_output.name`, e.g. `eDP-1`; kept if the output is not there yet).
- `ready`: turn the input on and start the desktop (twice is harmless). `exit`. Only with `--test-protocols` on the headless backend: `output-add` (answers `ok NAME`) and `output-remove NAME`, used by the tests to plug and unplug outputs.

### Reference code

`tinywl` (wlroots 0.20.2, CC0) is the base. `dwl` (GPL-3) is only read for behaviour, never copied. From dwl: a consumed key does not forward its release, compositor shortcuts do not repeat (a held console-switch key brought the screen back), and focus passes on when a window unmaps.

## Build

Needs Debian sid (wlroots 0.20): `gcc cmake ninja-build pkgconf libwlroots-0.20-dev libwayland-dev libfcft-dev libpixman-1-dev` (plus `libasan8 libubsan1` for the sanitizers and `clang-tidy`).

```
cmake -S . -B build -G Ninja -DEDE_WERROR=ON      # also -DEDE_SANITIZE=ON (use -DCMAKE_BUILD_TYPE=Debug) or -DEDE_ANALYZER=ON
cmake --build build && ctest --test-dir build --output-on-failure
clang-tidy -p build src/*.c
```

Options: `EDE_WERROR`, `EDE_SANITIZE` (ASan + UBSan), `EDE_ANALYZER` (`gcc -fanalyzer`). The test runs the binary with `--init-only` on the headless backend and the pixman renderer.

## Rules

- Security measures: section 5.1 of `08-compositor.md`, all in `CMakeLists.txt`. Dependencies come through pkg-config `IMPORTED_TARGET` (SYSTEM includes), so warnings and clang-tidy only look at our code.
- Every allocation and every system call is checked; strings always with a length; what arrives through the socket is untrusted.
- Each `wl_listener` is removed explicitly in the function that destroys its object.
- Nothing configurable in the code (see `00-directrices.md`): only safeguards.
- Work goes in `claude/<topic>` branches; never push to `main` (Jose merges with `--ff-only` after testing on the real screen).

## Tests

- `ctest`: `workspaces` (headless with `vinput` and the client `tests/shell_client.c`, which acts as the taskbar and the pager: windows hide and show with their workspace, a new window opens on the shown one, move to another workspace, cycling, minimize / activate / maximize / close from the taskbar, activating a window on another workspace, the pager asking for a workspace, next and previous not wrapping, bad `bind` arguments refused), `windows` (headless with `vinput` from `EDE_VINPUT` or `~/ede-work/test/vinput`, skipped without it: frame pixels, placement, active/inactive colours, the three buttons, double click, move by the title bar, resize by a border, keyboard actions, fixed-size and dialog windows, full screen, maximized at start; client `tests/window_client.c`), `ipc-parse` (parser unit tests and a fuzz smoke test with a fixed seed, no wlroots), `ipc` (a client sends good and bad commands and checks each reply), `layers` (headless, two outputs: a panel with an exclusive zone and a popup on each, pixels checked with `grim`, windows below the panel, scale, 100 cycles of an output coming and going with the panel running, outputs removed while their popup is open; the client is `tests/layer_client.c`), `applier` (end to end with the real `ede-compositor-apply`; skipped unless `EDE_CORE_TOOLS` is the `build/tools` directory of ede-core), `startup` (desktop after `ready`, after the timeout, and with no applier), `init-only` (backend, renderer and scene) and `headless-foot` (`tests/headless.sh`: foot is mapped and drawn, screenshot with `grim`, clean exit on SIGTERM; skipped if `foot`, `grim` or `python3` is missing). All also under ASan/UBSan. libFuzzer target of the parser: `-DEDE_FUZZ=ON` with clang and its fuzzer runtime (not in the VM `ede-sid`: untested).
- By hand with `vinput` (`ede/tools/cloud/vinput.c`, no modifiers): dragging the title bar of a foot window moves it (checked 2026-12-16); two windows, closing one, no errors from ASan/UBSan.
- **Real screen (VM `ede-sid`).** Without `WLR_RENDERER=pixman` the compositor fails at once (no GLES2 or Vulkan); the error only goes to the log.
  - Launch from SSH, on a free console (tty8; tty2 has a getty and a second session there fails with `VirtualTerminalAlreadyTaken`). Desktop session, with `--debug` when hunting a bug: `P=$HOME/ede-work/install; sudo chvt 8 && sudo systemd-run --collect -p User=jose -p PAMName=login -p TTYPath=/dev/tty8 -p StandardInput=tty-force -p StandardError=file:/home/jose/compositor.log -p Environment=WLR_RENDERER=pixman -p Environment=LD_LIBRARY_PATH=$P/lib -p Environment=XDG_DATA_DIRS=$P/share:/usr/share -p Environment=XDG_CONFIG_DIRS=$P/etc/xdg -p Environment=XDG_MENU_PREFIX=ede- -p Environment=PATH=$P/bin:/usr/bin:/bin -p WorkingDirectory=$HOME/ede-work/repos/ede-compositor $HOME/ede-work/repos/ede-compositor/build/ede-compositor --timeout 1800 --applier $P/bin/ede-compositor-apply -- sh -c "ede-panel & ede-desktop & exec foot"`. Back to the text console: `sudo chvt 1`.
  - The safeguard keys (Ctrl+Alt+Shift+Fn, Ctrl+Alt+Shift+Backspace) can clash with the laptop's own keys: send them from the VirtualBox menu (Input > Keyboard). Other ways out: `--timeout`, `pkill -TERM ede-compositor` over SSH, `sudo chvt 1`.
  - The console switch needs `polkitd` (logind asks it to authorise a normal user); with it installed the switch out and back works (2026-12-17). **EDE's package must depend on `polkitd`** (also for shutdown and the like through logind).
  - Pending: choose safeguard keys that do not clash with the host.
