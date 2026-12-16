# ede-compositor

The EDE Wayland compositor on top of wlroots 0.20, written in **C23** (GPL-2+). Plan, phases and decisions: `ede/docs/08-compositor.md`. Common rules: `ede/docs/00-directrices.md`. Language: documents in Spanish, code, comments and commits in English.

## Status

- **8.1.0** (merged): backend, renderer, allocator and scene open; CI.
- **8.1.1** (merged): `tinywl` rewritten in C23: xdg-shell windows and popups, click focus (focus goes to the next window when one closes), move and resize, console switch and exit, headless and nested. Only safeguards, nothing configurable. Tested on the real screen of the VM `ede-sid` (2026-12-16): cursor, typing in foot, move by dragging the title bar, console switch (Ctrl+Alt+F1 out, kernel Alt+F2 back) and exit with Ctrl+Alt+Backspace work. Alt+drag could not be tested (the host keeps it). `Failed to disable CRTC` appears in the log on each console switch (vmwgfx): harmless so far, to watch on real hardware. 
- **8.1.2** (branch `claude/8.1.2`; decisions in section 12 of `ede/docs/08-compositor.md`): IPC socket, parser with fuzz smoke test, configurable keyboard settings and bindings, startup with `ready`. The SQLite layer (`edelib::Db`) and the applier are in `ede-core`. The applier `ede-compositor-apply` (ede-core, commit after `c17ca56`) is done. Tested on the real screen of the VM `ede-sid` (2026-12-16, by Jose): layout from the database, a database binding and exit.
- **8.1.3** (branch `claude/8.1.3`, stacked on `claude/8.1.2`; decisions in section 13 of `ede/docs/08-compositor.md`): compositor side done and tested headless: any number of outputs with hotplug, integer scale per output, wlr-layer-shell (four layers, exclusive zones, keyboard interactivity, popups of layer surfaces), xdg-output always on, windows open below the panels on the output with the cursor, windows of a removed output come back. Not yet: the real screen, migrating `ede-panel` and `ede-desktop` (and `ede-desktop-conf`) to `Db`, running the EDE desktop on top.
- **8.1.4** (branch `claude/8.1.4`, stacked on `main` after 8.1.3; decisions in section 14 of `ede/docs/08-compositor.md`): window management. Server-side frames through xdg-decoration (title bar with title, minimize, maximize and close buttons, borders to resize by), maximize, full screen, minimize, double click on the title bar, placement (cascade or centre, dialogs on their parent), keyboard actions. Tested headless (`windows`); **not yet on the real screen**.

Files: `src/main.c` (options, startup, teardown), `src/output.c`, `src/view.c` (windows), `src/input.c` (keyboard, pointer, cursor, seat, safeguard keys, running bindings), `src/ipc.c` (socket in the event loop), `src/ipc_parse.c` (line framing, command parser, `exec` word splitter: pure C, fuzzed), `src/config.c` (`set`, `bind`, `unbind`, key combinations, keymap), `src/spawn.c`, `src/layer.c` (wlr-layer-shell: arrangement, keyboard, popups), `src/decor.c` (window frames: title bar buffer drawn with pixman and fcft, hit testing), `src/view.c` also holds maximize, full screen, minimize, placement and the clicks on frames, `src/server.h`. `protocols/` has the XML of wlr-layer-shell (wlroots does not ship its header: CMake makes it with `wayland-scanner`, so the build needs `libwayland-bin`).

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
- `set decoration.title_height N` (16-64), `decoration.border_width N` (1-16), `decoration.font NAME` (fcft name, e.g. `sans:size=10`), `decoration.active_bg|active_fg|inactive_bg|inactive_fg #rrggbb`, `window.placement cascade|center`, `window.double_click_ms N` (100-2000). A frame is drawn only for windows that use xdg-decoration (the compositor always answers server-side); the others draw their own.
- Key actions for windows: `close-window`, `maximize-window` (toggle), `minimize-window`, `restore-window` (the last minimized one; until 8.1.5 there is no taskbar to bring them back with the mouse).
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
- `main` stays empty of reimplementation work until the plan says so; work goes in `claude/<topic>` branches (never push to `main`).

## Tests

- `ctest`: `windows` (headless with `vinput` from `EDE_VINPUT` or `~/ede-work/test/vinput`, skipped without it: frame pixels, placement, active/inactive colours, the three buttons, double click, move by the title bar, resize by a border, keyboard actions, fixed-size and dialog windows, full screen, maximized at start; client `tests/window_client.c`), `ipc-parse` (parser unit tests and a fuzz smoke test with a fixed seed, no wlroots), `ipc` (a client sends good and bad commands and checks each reply), `layers` (headless, two outputs: a panel with an exclusive zone and a popup on each, pixels checked with `grim`, windows below the panel, scale, 100 cycles of an output coming and going with the panel running, outputs removed while their popup is open; the client is `tests/layer_client.c`), `applier` (end to end with the real `ede-compositor-apply`; skipped unless `EDE_CORE_TOOLS` is the `build/tools` directory of ede-core), `startup` (desktop after `ready`, after the timeout, and with no applier), `init-only` (backend, renderer and scene) and `headless-foot` (`tests/headless.sh`: foot is mapped and drawn, screenshot with `grim`, clean exit on SIGTERM; skipped if `foot`, `grim` or `python3` is missing). All also under ASan/UBSan. libFuzzer target of the parser: `-DEDE_FUZZ=ON` with clang and its fuzzer runtime (not in the VM `ede-sid`: untested).
- By hand with `vinput` (`ede/tools/cloud/vinput.c`, no modifiers): dragging the title bar of a foot window moves it (checked 2026-12-16); two windows, closing one, no errors from ASan/UBSan.
- **Real screen (VM `ede-sid`), 2026-12-16:** with `WLR_RENDERER=pixman` the compositor starts on the DRM backend (`vmwgfx`, 1280x800), maps a foot window and shows no errors. **Still to check by hand:** cursor, typing, Alt+drag, console switch and exit by keyboard. The VM has no 3D, so without `WLR_RENDERER=pixman` it fails at once (no GLES2 or Vulkan); the error only goes to the log.
  - Launch from SSH, on a free console (tty8; tty2 has a getty and a second session there fails with `VirtualTerminalAlreadyTaken`): `sudo chvt 8 && sudo systemd-run --collect -p User=jose -p PAMName=login -p TTYPath=/dev/tty8 -p StandardInput=tty-force -p StandardError=file:/home/jose/compositor.log -p Environment=WLR_RENDERER=pixman -p WorkingDirectory=$PWD $PWD/build/ede-compositor --timeout 600 -- foot`.
  - The safeguard keys (Ctrl+Alt+Fn, Ctrl+Alt+Backspace) clash with the laptop's own keys: send them from the VirtualBox menu (Input > Keyboard > Insert Ctrl-Alt-Fn / Ctrl-Alt-Backspace). Other ways out: `--timeout`, `pkill -TERM ede-compositor` over SSH, `sudo chvt 1`.
  - Results (2026-12-16): Ctrl+Alt+Backspace leaves cleanly (after the SSH launch the screen stays black because tty8 has no getty: `sudo chvt 1`). Ctrl+Alt+F1/F2 reached the compositor ("switching to console N") but logind answered "Could not switch session: Permission denied", also from a real login on tty2: **the VM had no `polkitd`**, which logind asks to authorise the console switch for a normal user. `polkitd` installed afterwards; the retry is pending. **EDE's package must depend on `polkitd`** (also for shutdown and the like through logind). Alt+drag cannot be tested on this host: the laptop keeps Alt+drag to move its own windows. Dragging the foot title bar does move the window.
  - Pending: choose safeguard keys that do not clash with the host (8.1.2, with the configuration).