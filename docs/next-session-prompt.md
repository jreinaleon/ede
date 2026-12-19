# Prompt for the next session (rewritten 2026-12-19, after the subtree layout)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor, Wayland, patched FLTK 1.4, C++23).

Everything lives in ONE repository, `github.com/jreinaleon/ede`: the 42 components are folders of its tree (subtrees with their full history; `tools/components.sh` lists them). The original per-component repositories were deleted on 2026-12-19, except `ede-core`, which is kept on GitHub as an unused copy (`ede` is the source of truth). Clone `ede` and read, as its root `CLAUDE.md` says: its core rules, `docs/STATUS.md` (the restart point), `docs/01-repositories.md` and the `CLAUDE.md` of the component folder you work in. Install the hooks once (`tools/hooks/install.sh`). Do not read `docs/for-jose/`: those documents are for me.

State (2026-12-18): phases 8.1.0 to 8.1.7 of the compositor are merged into `main` of `ede`; 8.1.0 to 8.1.5 are accepted on the real screen; of 8.1.6 only the clipboard has been tried on it and **the rest of 8.1.6 and all of 8.1.7 are not tried on it yet**. On 2026-12-18 only housekeeping was done, no code of the compositor changed: all components are in the series 2.99 (inside `ede` the third digit counts the commits that touch the component's folder since the tag `v2.99.0` of `ede`; the per-component tags `<name>/v2.99.0` mark the import commits), nobody asks for a minimum version of another EDE package, every program answers `--version`, every repository has `COPYING` and SPDX headers (`reuse lint` in the common CI), `tools/build.sh MODULE` builds a module with only what it needs (`tools/modules.txt`), `ede-calc` also builds with only FLTK, and the quality checks (`tools/check/`, `tools/hooks/`, CI) are described in `docs/rules/quality.md`. The component CI workflows (`.github/workflows/component.yml`) still clone sibling repositories that no longer exist: they have not been adapted to the tree yet. There is no FLTK in the cloud session, so compiled code is not checked until that CI is adapted.

What is waiting for me (ask me which one to start; do not start one by yourself):
1. The real-screen tests of 8.1.6 and 8.1.7: lists in `docs/STATUS.md` ("PENDING TESTS") and in the Tests section of `compositor/ede-compositor/CLAUDE.md`. If something fails, fix it on `claude/<topic>` first; the tests (ctest, ASan/UBSan, clang-tidy, -fanalyzer) must pass before saying it is done.
2. Licences of `ede-data`, `ede-fltk`, `ede-themes` and `ede-files` (none has `COPYING` yet).
3. Remove the 11 menu classes of `ede-core` that are copies of FLTK's (and decide about `MenuTooltip.cpp` and `WindowUtils.cpp`), migrating `ede-desktop`, `ede-applet-taskbar` and `ede-applet-start-menu` to FLTK 1.4.3's classes; it needs a test on the real screen. Details in the `CLAUDE.md` of `ede-core`.
4. The licence of `flCalc` in `ede-calc` (is the SourceForge project `flcalc`, GPL 2, the same program?); after that its SPDX headers.
Later: `ede-files` port (still has X11), finishing the port of `games/` (`emame` kept for now), adapting the CI to the tree, Super for the start menu, the first `.deb` on a clean sid VM, the catalogue of applications.

Decisions of mine you must not reopen:
- Do NOT change the default bindings in `defaults.sql` (Ctrl+Alt+Backspace, Ctrl+Alt+Fn, Ctrl+Alt+Left/Right, Ctrl+Alt+1..4): they clash with the host; I use the VirtualBox virtual keyboard.
- The resize throttle is dropped for good. FLTK has no primary selection on Wayland and will not be touched.
- Versions: the series, the third digit from git, no hand-written versions (`docs/rules/versions-and-headers.md`). `ede-compositor` and `ede-games` keep a third digit of 0.

How to work:
- **Merging:** I gave permission to merge without asking only for the conversation of 2026-12-18. It does not carry over: in this one, never push to `main` without my explicit OK for that push (then `--ff-only`, and check the remote; the `pre-push` hook needs `EDE_ALLOW_MAIN=1` for that one command).
- Deleting branches and pushing tags are mine (the proxy refuses them; Jose uses Termux with his own token). Give me one command per answer, with `git --no-pager`, as a single file to download if it is long, **with a new file name each time** (two downloads with the same name made me run an old script).
- When you build a list of branches to delete, take it from `git ls-remote`, subtract every branch that `STATUS.md` says to keep (`ede-core`: `master`, `claude/C01-deps`, `claude/C15-wayland`, `claude/split-prep`), and only then send it.
- There is no FLTK in the cloud session: the compiled code is checked by the CI on GitHub, so look at the run.
- New branch `claude/<topic>` from `main` of `ede`; update that component's `CLAUDE.md` in the same commit and `STATUS.md` after the merge. The helpers `tools/helpers/commit.sh` and `tools/helpers/spdx.py` are copies of the ones used in the cloud session.

Things learned (still true): the database path is compiled into `libedelib` from `CMAKE_INSTALL_PREFIX` (install `ede-core` configuring with `-DCMAKE_INSTALL_PREFIX=$HOME/ede-work/install`); on the real screen `sudo chvt 1; pkill -TERM ede-compositor`, empty `~/compositor.log`, then the launch command of `ede-compositor/CLAUDE.md` or `startede-compositor`; logs have binary bytes (`grep -a`); the headless tests use `tests/session.sh` and `vinput` plus `grim`; the `.deb` is built with `tools/make-deb.sh`.
