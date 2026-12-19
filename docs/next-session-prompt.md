# Prompt for the next session (rewritten 2026-12-19, end of the second working period of the day)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor, Wayland, patched FLTK 1.4, C++23).

Everything lives in ONE repository, `github.com/jreinaleon/ede`: the 42 components are folders of its tree (subtrees with their full history; `tools/components.sh` lists them). `ede` is the source of truth. Clone `ede` and read, as its root `CLAUDE.md` says: its core rules, `docs/STATUS.md` (the restart point), `docs/01-repositories.md` and the `CLAUDE.md` of the component folder you work in. Install the hooks once (`tools/hooks/install.sh`). Do not read `docs/for-jose/`: those documents are for me.

State (2026-12-19): phases 8.1.0 to 8.1.7 of the compositor are merged into `main` of `ede`; 8.1.0 to 8.1.5 are accepted on the real screen; of 8.1.6 only the clipboard has been tried on it and **the rest of 8.1.6 and all of 8.1.7 are not tried on it yet**. `games/` is finished and `ede-files` is ported (both in `main`; `ede-files` real operations untested, binary still `efiler`). The compositor code did not change. The component CI workflows (`.github/workflows/component.yml`) still clone sibling repositories that no longer exist; there is no FLTK in the cloud session unless `tools/cloud/` is used (see `docs/00-guidelines.md`, section 8).

**Branches on GitHub that are NOT merged (2026-12-19). None goes into `main` without my OK for that push, and the first four need my real-screen test first:**

| Branch | What | Depends on | Hash |
|---|---|---|---|
| `claude/menu-fltk14-migration` | removes 12 FLTK-copied menu files of `ede-core`, migrates `ede-desktop`, taskbar and start menu to FLTK 1.4 classes (the per-item tooltip of the start menu is lost) | from `main` | `730e4d2` |
| `claude/themes` | 12 themes (`theme.conf` folders in `base/ede-data/themes/`), `ede-appearance` theme choice and FLTK schemes, `docs/appearance.md` | from `main` | `600204e` |
| `claude/accessibility` | visual accessibility (high-contrast themes, font size, title height, cursor size) and `docs/accessibility.md` with the pending table A.1 to D.3 (all pending) | `claude/themes` | `fb39936` |
| `claude/new-games` | `emines`, `esudoku`, `echess` (with a 53-line opening book) and Klondike inside `ecasino` (start dialog Casino/Solitaire/Quit); tests with `ctest`; all pending a real-screen play | from `main` | `317659e` |
| `claude/edelib-audit` | `docs/edelib-audit.md`: of 372 exported functions, 213 used by EDE, 84 only by edelib itself, 23 own-class helpers, 22 only examples and tests, 30 unused; nothing removed | from `main` | `57ade30` |

`claude/menu-fltk14-audit` is obsolete (I delete it). After merging a branch, update `docs/STATUS.md`, this file and, for the games, row 48 of `docs/02-application-catalog.md` (it still says "No other new games planned").

What is waiting for me (ask me which one to start; do not start one by yourself):
1. The real-screen tests of 8.1.6 and 8.1.7: lists in `docs/STATUS.md` ("PENDING TESTS") and in the Tests section of `compositor/ede-compositor/CLAUDE.md`. If something fails, fix it on `claude/<topic>` first; the tests (ctest, ASan/UBSan, clang-tidy, -fanalyzer) must pass before saying it is done.
2. Playing the new games and testing the menu, theme and accessibility branches on the real screen (table above); then the merges, one at a time, each with my OK.
3. Licences of `ede-data`, `ede-fltk`, `ede-themes` and `ede-files` (none has `COPYING` yet), the final name of `ede-files`, and the licence of `flCalc` in `ede-calc`.
4. Open decisions about themes: `BorderWidth` and `Font` in `[Frame]`, a `Wallpaper` key, translated theme names, dark icon themes, the Gruvbox licence, keeping `default-dark`.
5. The edelib audit: decide which unused functions and classes go (`docs/edelib-audit.md`, pending items 1 and 2), and a second part: list the edelib classes that FLTK 1.4 already covers (I asked "why so many functions?" and the answer was that edelib also does the work of Glib, GIO and libdbus).
6. Accessibility: the next small step I offered is C.1/C.2, the screen zoom control in `ede-appearance` using `output.NAME.scale`. Sticky/slow/bounce keys, the magnifier and the screen reader wait for my go-ahead; A.4 (AT-SPI in `ede-fltk` or only in edelib) and A.5 (speech-dispatcher) need my decision.
Later: translations of the new games, an opening-book/transposition-table improvement for `echess` if I ask, adapting the CI to the tree, Super for the start menu, the first `.deb` on a clean sid VM, the catalogue of applications.

Decisions of mine you must not reopen:
- Do NOT change the default bindings in `defaults.sql` (Ctrl+Alt+Backspace, Ctrl+Alt+Fn, Ctrl+Alt+Left/Right, Ctrl+Alt+1..4): they clash with the host; I use the VirtualBox virtual keyboard.
- The resize throttle is dropped for good. FLTK has no primary selection on Wayland and will not be touched.
- Versions: the series, the third digit from git, no hand-written versions (`docs/rules/versions-and-headers.md`). `ede-compositor` and `ede-games` keep a third digit of 0.

How to work:
- **Merging:** I gave permission to merge without asking only for the conversation of 2026-12-18. It does not carry over: in this one, never push to `main` without my explicit OK for that push (then `--ff-only`, and check the remote; the `pre-push` hook needs `EDE_ALLOW_MAIN=1` for that one command).
- Deleting branches and pushing tags are mine (the proxy refuses them; Jose uses Termux with his own token). Give me one command per answer, with `git --no-pager`, as a single file to download if it is long, **with a new file name each time** (two downloads with the same name made me run an old script).
- When you build a list of branches to delete, take it from `git ls-remote`, subtract every branch that `STATUS.md` says to keep (`ede-core`: `master`, `claude/C01-deps`, `claude/C15-wayland`, `claude/split-prep`), and only then send it.
- The cloud session has no FLTK by default: `tools/cloud/` builds the patched FLTK 1.4.3 (prefix `/home/claude/prefix` in the last session) and the games and `ede-files` were built and run with it (ASan/UBSan, headless Weston). The rest of the compiled code is checked by the CI on GitHub.
- New branch `claude/<topic>` from `main` of `ede`; update that component's `CLAUDE.md` in the same commit and `STATUS.md` after the merge. The helpers `tools/helpers/commit.sh` and `tools/helpers/spdx.py` are copies of the ones used in the cloud session.

Things learned (still true): the database path is compiled into `libedelib` from `CMAKE_INSTALL_PREFIX` (install `ede-core` configuring with `-DCMAKE_INSTALL_PREFIX=$HOME/ede-work/install`); on the real screen `sudo chvt 1; pkill -TERM ede-compositor`, empty `~/compositor.log`, then the launch command of `ede-compositor/CLAUDE.md` or `startede-compositor`; logs have binary bytes (`grep -a`); the headless tests use `tests/session.sh` and `vinput` plus `grim`; the `.deb` is built with `tools/make-deb.sh`.

More things learned on 2026-12-19: the commit-msg hook rejects accented letters in commit messages and the pre-commit hook rejects any identity but Jose's (commit with `git -c user.name="Jose Reina Leon" -c user.email=jreinaleon@gmail.com`); to look at a window without a screen, run it on headless Weston (`weston --backend=headless --socket=wl-test`) and draw it with `Fl_Image_Surface` into a PPM; with FLTK 1.4.3 on Wayland `Fl::run()` does not return when `hide()` is called from a timeout callback (use a loop `while (Fl::first_window()) Fl::wait(0.1);`); in FLTK 1.4 `Fl_Widget::argument(long)` overwrites the user data of the callback, so do not use both; `ctest` runs the rules tests of `games/` (`ede_game_test()`).
