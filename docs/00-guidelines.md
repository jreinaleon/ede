# EDE Desktop 3.0 — Common guidelines

These rules apply to every repository. Each repo has its own `CLAUDE.md` with the specifics; if it contradicts this document, this document wins unless the `CLAUDE.md` says the opposite explicitly.

## 1. Project
- Modernised Equinox Desktop Environment: **Wayland only** (no X11 code), own compositor **`ede-compositor`** on wlroots 0.20 (see `08-compositor.md`), patched **FLTK 1.4** (repo `ede-fltk`), **C++23** for the programs and **C23** for the compositor. The labwc session (`startede-labwc`) is **frozen** (Jose, 2026-12-17): it is not maintained, only kept until it is decided whether to delete it.
- **One repository per component** (Jose's decision, 2026-12-10), all public under `jreinaleon`. List, dependencies and build order in `01-repositories.md`.
- Long-term goal: **every component depends only on edelib** (`ede-core`); applets also on the panel SDK. Whatever is still coupled is written down in the component's `CLAUDE.md` as pending.
- **Platform: Debian sid** (wlroots 0.20 from the distribution; Jose, 2026-12-17: everything on sid, Debian 13 is out of the plan, CI included). Targets: the sid VM `ede-sid`, real hardware with sid, and Debian 14 when it arrives. Other distributions only if they ship wlroots 0.20.
- Reference for behaviour: **Cinnamon** (the desktop Jose uses).

## 2. Way of working
1. **One session = one repository** (or one task of one). At the start, clone `jreinaleon/ede` and read this document, `STATUS.md` (the restart point), `01-repositories.md` and the repo's `CLAUDE.md`. Nothing else unless the task crosses components.
2. Working branch `claude/<topic>` from `main`. **Never** push to `main`: Jose tests in the VM and merges with `--ff-only`.
3. When finished: update the repo's `CLAUDE.md` (state, pending, tests) in the same commit, and `docs/STATUS.md` if the restart point changes. **`STATUS.md` and the plan record what has been merged, so they are updated after Jose merges and pushes, not before** (the audit of 2026-12-17 found that the state written before the merges of 8.1.7 was never corrected).
4. A change that touches two repos: one commit in each, noted in both `CLAUDE.md`. Changes to the edelib API or the panel SDK: bump the version and tell the dependents.
5. Tests in the VM follow `03-test-order.md`, from most to least important; the cases of each component are in its `CLAUDE.md` ("Tests in the VM" or "Tests on the real screen").
6. **All documentation lives on GitHub** (Jose's decision, 2026-12-11): general documents in `ede/docs/`, component documents in each `CLAUDE.md`. The claude.ai project only holds one document that points here, and Claude's memory only keeps pointers and working preferences.

## 3. Language
- **Everything that is pushed to GitHub is in English**: code, comments, commit messages, branch names, `CLAUDE.md` files and every document, `docs/` included (Jose's decision, 2026-12-17). This replaces the old rule that documents were in Spanish.
- The only exception is the **translations of the desktop and of the compositor** (the message catalogues the user sees), which of course are in each language.
- Existing Spanish documents are not hunted down: **each document is translated whole into English when it next needs to be touched**. If translating changes its file name, update every link that points to it.
- Conversation with Jose is in Spanish.

## 4. Talking with Jose
- **One thing to run per answer** (one command or one block); `git --no-pager`.
- Long output goes to a log with a summary (`> ~/x.log 2>&1; echo "EXIT=$?"; tail ...`). Long scripts as a download (long heredocs get corrupted when pasted into the VM console; over SSH they work).
- VM: `ede-sid` (Debian sid in VirtualBox, `ssh ede-sid`, 127.0.0.1:2225). Sessions with Jose normally run inside it; repos in `~/ede-work/repos/<repo>`, prefix `~/ede-work/install`. How to start the compositor on the real screen and the headless tests: `STATUS.md` ("How to resume") and the Tests section of `ede-compositor/CLAUDE.md`. The older VMs (Debian 13 with labwc, and the reference VMs of EDE 1 and 2.1) are described in `05-reference-vms.md`.

## 5. Code
- Wayland only: integrate through protocols (layer-shell, foreign-toplevel, ext-workspace…) or, for what has no protocol, the compositor's IPC through `edelib/CompositorSession.h` (the frozen labwc session has `edelib/LabwcSession.h`).
- RAII; no manual `new`/`delete` in new code except FLTK widgets with an owner. Remove dead code.
- No shell with user text; privileged things through the system D-Bus (logind, timedated, polkit). D-Bus with `edelib::EdbusConnection`; nothing blocking in a callback (defer with `Fl::add_timeout(0, ...)`).
- **Degrade gracefully**: without a service or protocol, hide or warn; never hang or leave holes.
- Nothing heavy in signal handlers (self-pipe and main loop).
- Every program with a window: app_id = program name (`EDE_APPLICATION`) and a `.desktop` file with that name, installed by its own repo.
- Licences: edelib LGPL-2+, the rest GPL-2+.
- **Nothing configurable in the code** (Jose, 2026-12-16): values, keys and texts live outside; in the code only safeguards. Configuration and texts in SQLite, details in `08-compositor.md` (sections 2 and 3).
- **Security to the maximum** (Jose, 2026-12-16): compositor in C23 and the rest in C++23; in both, strict warnings, static analysis, hardened binaries, ASan/UBSan and checking of every input. Measures in `08-compositor.md` (5.1).

## 6. Commits
- Small and by topic; the body explains what was failing, why and how it was tested. Identity `Jose Reina Leon <jreinaleon@gmail.com>`; the session's attribution lines at the end.

## 7. Building
- Everything: `ede/tools/build-all.sh --prefix DIR` (patched FLTK, ede-core and each repo in order).
- One component: `cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$P -DCMAKE_INSTALL_PREFIX=$P && cmake --build build && cmake --install build`.
- Install with a temporary `HOME` if the component copies something to `~/Desktop` (ede-desktop).

## 8. Testing (before calling something done)
- **Compositor tests** (current): the compositor runs headless (`WLR_BACKENDS=headless WLR_RENDERER=pixman ede-compositor --test-protocols`) with `vinput` for input and `grim` for screenshots, and `ctest --test-dir ede-compositor/build` runs the suite (also with ASan/UBSan, clang-tidy and `-fanalyzer`); details in `STATUS.md` ("How to resume"). The real screen of `ede-sid` is the test that counts for merging.
- **Cloud environment** (for the frozen labwc session and for components that do not need the own compositor): labwc 0.7.1 and sway 1.9 headless (`WLR_BACKENDS=headless WLR_RENDERER=pixman`), weston headless (no layer-shell); screenshots with `grim`; input with **vinput** (persistent virtual mouse and keyboard; `wlrctl`/`wtype` remove the device after each command and falsify the menu and focus tests); private D-Bus buses and simulated services; ASan/UBSan with a separate prefix.
  - **Setting it up** (each Claude session starts with empty space; it is not kept between chats): `tools/cloud/setup.sh ede-desktop [other components]` installs the dependencies and builds patched FLTK, ede-core, ede-data, the requested components and vinput in `~/ede-cloud` (`EDE_CLOUD`); about 2 minutes. Running it again updates and rebuilds (FLTK only the first time).
  - **Using it**: `. tools/cloud/env.sh` in each shell; `tools/cloud/start.sh ede-desktop` starts headless labwc (1280×720), vinput and the program, with a disposable `HOME=$EDE_HOME` and logs in `$EDE_CLOUD/log`; `tools/cloud/send.sh 'move 300 300\nclick right' 1` sends commands to vinput (`move`, `click [right|middle]`, `dclick`, `press`/`release` to drag, `wheel N`, `key NAME`, `type TEXT`) and waits; `grim shot.png`.
  - Limits: labwc 0.7.1 does not give the keyboard to an `on_demand` layer when it is clicked (0.8.3 does: test it in the VM); processes stop soon after each answer ends (run `start.sh` again).
- **VM** (`ede-sid`): the real session; it is the test that counts for merging.

## 9. Done
It builds with no new warnings, the tests pass (also with sanitizers), the behaviour has been tested, the commit explains cause and test, the `CLAUDE.md` is up to date and the branch is on GitHub.

## 10. New component
Own repo `ede-<name>` (or `ede-applet-<name>`), created from the `CLAUDE.md` template of any repo, with CI that calls the reusable workflow `jreinaleon/ede/.github/workflows/component.yml@main`; add it to `01-repositories.md` and to `tools/repos.txt`. If it only needs an FLTK window, without edelib (like ede-calc), so that it works on any desktop.
