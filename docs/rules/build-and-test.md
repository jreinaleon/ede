# Building, testing and done

## Building
- Everything: `ede/tools/build-all.sh --prefix DIR` (EDE's FLTK, ede-core and each repo in order). The FLTK is the branch `claude/accesskit-prototype` of `jreinaleon/fltk`, kept merged with its `master`: see `base/ede-fltk/CLAUDE.md`.
- One module and what it needs to compile: `ede/tools/build.sh --prefix DIR MODULE` (for example `ede-applet-clock` builds ede-fltk, ede-core, ede-panel and the applet; `--list` shows the chain, `--run` adds what it needs at run time, `--no-deps` only the module). The dependencies are declared once, in `tools/modules.txt` (BUILD and RUN columns); `tools/check/modules.sh [CLONES_DIR]` keeps that file in line with the `find_package()` of each `CMakeLists.txt` and the "Depends on" of each `CLAUDE.md`. When either changes, change `modules.txt` in `ede` too.
- One component by hand: `cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$P -DCMAKE_INSTALL_PREFIX=$P && cmake --build build && cmake --install build`.
- Install with a temporary `HOME` if the component copies something to `~/Desktop` (ede-desktop).

## Testing (before calling something done)
- **Compositor tests** (current): the compositor runs headless (`WLR_BACKENDS=headless WLR_RENDERER=pixman ede-compositor --test-protocols`) with `vinput` for input and `grim` for screenshots, and `ctest --test-dir ede-compositor/build` runs the suite (also with ASan/UBSan, clang-tidy and `-fanalyzer`); details in `STATUS.md` ("How to resume"). The real screen of `ede-sid` is the test that counts for merging.
- **Cloud environment** (for the frozen labwc session and for components that do not need the own compositor): labwc 0.7.1 and sway 1.9 headless (`WLR_BACKENDS=headless WLR_RENDERER=pixman`), weston headless (no layer-shell); screenshots with `grim`; input with **vinput** (persistent virtual mouse and keyboard; `wlrctl`/`wtype` remove the device after each command and falsify the menu and focus tests); private D-Bus buses and simulated services; ASan/UBSan with a separate prefix.
  - **Setting it up** (each Claude session starts with empty space; it is not kept between chats): `tools/cloud/setup.sh ede-desktop [other components]` installs the dependencies and builds patched FLTK, ede-core, ede-data, the requested components and vinput in `~/ede-cloud` (`EDE_CLOUD`); about 2 minutes. Running it again updates and rebuilds (FLTK only the first time).
  - **Using it**: `. tools/cloud/env.sh` in each shell; `tools/cloud/start.sh ede-desktop` starts headless labwc (1280×720), vinput and the program, with a disposable `HOME=$EDE_HOME` and logs in `$EDE_CLOUD/log`; `tools/cloud/send.sh 'move 300 300\nclick right' 1` sends commands to vinput (`move`, `click [right|middle]`, `dclick`, `press`/`release` to drag, `wheel N`, `key NAME`, `type TEXT`) and waits; `grim shot.png`.
  - Limits: labwc 0.7.1 does not give the keyboard to an `on_demand` layer when it is clicked (0.8.3 does: test it in the VM); processes stop soon after each answer ends (run `start.sh` again).
- **VM** (`ede-sid`): the real session; it is the test that counts for merging.

## Done
It builds with no new warnings, the tests pass (also with sanitizers), the behaviour has been tested, the commit explains cause and test, the `CLAUDE.md` is up to date and the branch is on GitHub.
