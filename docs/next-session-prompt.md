# Prompt for the next session (written 2026-12-17, end of the 8.1.7 session)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor), after 8.1.7.

Start by reading, as the CLAUDE.md of `~/ede-work/repos/ede` says: the core rules of `CLAUDE.md`, `docs/STATUS.md`, `docs/01-repositories.md` and the `CLAUDE.md` of `ede-compositor`. Then sections 17 and 18 of `docs/08-compositor.md`.

State (2026-12-17): phases 8.1.0 to 8.1.7 are merged into `main` and pushed in every repo (`ede-compositor`, `ede-core` 3.3, `ede-session`, `ede-screen-lock`, `ede-shutdown`, `ede-keyboard-conf`, `ede-applet-keyboard-layout`, `ede-appearance`, `ede-desktop`, `ede`) and the two new repositories `ede-input-conf` and `ede-shortcuts-conf`; CI is green everywhere. On the evening of 2026-12-17 the documentation was audited and brought up to date (branch `claude/docs-audit` in `ede` and in each component; documents renamed to English, labwc session frozen, everything on Debian sid): read `docs/STATUS.md` for what was decided. 8.1.0 to 8.1.5 are accepted on the real screen. **8.1.6 and 8.1.7 have not been tried on the real screen**: Jose asked to do all of 8.1.7 first and test afterwards. Everything is installed in `~/ede-work/install` (the session that was running when it was installed still uses the old binaries: restart it).

What I want now:
1. Ask me what results I have from the pending tests: `docs/STATUS.md` ("PENDING TESTS") and the Tests section of `ede-compositor/CLAUDE.md` (8.1.7 items 1 to 15 and the 8.1.6 list). If something fails, fix it on `claude/<topic>` before anything else; tests (ctest, ASan/UBSan, clang-tidy, -fanalyzer) must pass before saying it is done.
2. When they pass, mark them in the `CLAUDE.md` files ("Tests in the VM" / "Tests on the real screen"), update `STATUS.md`, and close 8.1.7: the criterion of section 8 is "Jose uses it daily". Then propose what comes next (see "Not done, on purpose" in section 18, the `.deb` on a clean sid VM, Xwayland, a polkit agent of our own, restoring default shortcuts, the catalogue of applications in `docs/02-application-catalog.md`).

Decisions of mine you must not reopen:
- Do NOT change the default bindings in `defaults.sql` (Ctrl+Alt+Backspace, Ctrl+Alt+Fn, Ctrl+Alt+Left/Right, Ctrl+Alt+1..4): they clash with the host, I use the VirtualBox virtual keyboard.
- The resize throttle is dropped for good.
- The middle button and Ctrl+V are different selections (primary and clipboard); FLTK has no primary selection on Wayland and will not be touched.

Things learned:
- The database path is compiled into libedelib from `CMAKE_INSTALL_PREFIX` (ede-core): install ede-core configuring with `-DCMAKE_INSTALL_PREFIX=$HOME/ede-work/install`; `cmake --install --prefix` is not enough.
- Real screen: `sudo chvt 1; pkill -TERM ede-compositor`, empty `~/compositor.log`, then the launch command of `ede-compositor/CLAUDE.md`, or `startede-compositor` (log in `~/.local/state/ede/compositor.log`). Logs have binary bytes: `grep -a`.
- Headless tests: `tests/session.sh` and `tests/session_client.c` are the base for new protocols; a headless session with panel, desktop and `vinput` plus `grim` works for screenshots (see `docs/STATUS.md`, "How to resume"). The compositor's `--debug` shows the IPC lines.
- The `.deb` is built with `tools/make-deb.sh` (a user and mount namespace, no root); the package only was checked unpacked and headless.
- CI of the component repositories installs the packages of `tools/deps-build.txt` (on `debian:sid`); `ede-core` has its own list in `.github/workflows/ci.yml`.

How to work: decide the technical side and document it (section 19 of `08-compositor.md` for the next phase); ask me only about plan changes, irreversible things and manual steps. New branch `claude/<topic>` from `main` in each repo you touch. Pushing to `main`, rerunning CI and deleting branches on GitHub need my explicit OK each time. Commits with my identity (Jose Reina Leon <jreinaleon@gmail.com>); local and GitHub copies must match (no local-only branches).
