# Prompt for the next session (updated 2026-12-23, after the accessibility work)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor, Wayland, FLTK 1.4.3 with our patches, C++23).

The FLTK rule (mine, 2026-12-23): the desktop is built with FLTK 1.4.3 and the patches of `base/ede-fltk/patches/`; no FLTK 1.5. Screen reader support is patch 0010, developed on the branch `ede-1.4.3` of the fork. It needs `cargo` to build; my real-screen test of it is 9.3.

Everything is in one repository, `jreinaleon/ede` (the components are folders). Read its `CLAUDE.md`, `docs/rules/README.md`, the restart point of `docs/STATUS.md`, `docs/pending-tests.md` and the `CLAUDE.md` of the component you work in. Do not read `docs/for-jose/`. Merge into `main` without asking, once the work is done (standing permission).

State (2026-12-23): `main` has all the finished work; the restart point of `docs/STATUS.md` is the current list. Merged on 2026-12-23: accessibility (compositor keys, magnifier and screen reader keyboard, `ede-accessibility-conf`, keyboard use of panel, desktop and login screen, FLTK patches 0010 and 0011), the return to FLTK 1.4.3 and `apps/ede-web`, EDE's own browser on WPE WebKit (tried headless on Ubuntu with WPE built from source, not on Debian sid). Merged on 2026-12-22: several accounts and OAuth (Google, Microsoft) in `ede-mail`; `apps/ede-calendar`, `apps/ede-mail`, `apps/ede-music` (front end of mpd) and `apps/ede-player` (front end of mpv), with Spanish catalogues; the missing translations of Paint, the image viewer and FLTK's dialogs; `apps/ede-paint` and the editing tools of the image viewer; `base/ede-office-core` (the Calc formula engine and the Markdown/CSV core of Writer: two libraries and `edesheet-eval`, no window yet), and `base/ede-editor-core` (the editor base split from `ede-ide`) with `apps/epad` on it. All of this was built and tested in the cloud (Ubuntu 24.04, headless); nothing of the office and editor bases or the new programs has been built on Debian sid or seen on the real screen (limits of each program in its `CLAUDE.md`). Merged on 2026-12-21: the graphical login (greetd, `session/ede-greeter`), EDE's polkit agent and the Spanish translation of the whole desktop (the compositor stays in English). The CI of `ede` compiles no component.

Next for the browser, after my test 6.18: what fails there; then GPU drawing (DMA-BUF) if it is slow, and trying the OAuth sign-in of the mail program in it (`apps/ede-web/CLAUDE.md`, Pending).

For OAuth in the mail program I have to register a client ID with Google and Microsoft (`apps/ede-mail/CLAUDE.md`); without a keyring on `ede-sid` passwords and sign-ins are asked for at each start.

Two lines of work are open:

1. Tests on the real screen (mine). First, on `ede-sid`: pull `main`, `sudo apt install cargo libsystemd-dev orca at-spi2-core libcmark-dev libgmime-3.0-dev libcurl4-openssl-dev libssl-dev libsecret-1-dev libwpewebkit-2.0-dev mpv mpd` (without the `-dev` packages the build fails, without `mpv` and `mpd` video and music do not play; optional: `gnuplot-nox` for the charts, `libpcre2-dev` for the highlighting of the editor), rebuild into `~/ede-work-v2/install`, and into `/opt/ede` for the login screen. There is no record that the translation was installed there: look for wrong wording and cut texts, above all in the panel and its applets. Then `docs/pending-tests.md` from 5.7 on (6.14 to 6.18 are the calendar, music, video, mail and web browser; plus 5.17, 2.9, 2.10, 3.5, 3.9, 3.10, and 6.13, `epad`, with 6.1 to check that `ede-ide` still behaves) the accessibility tests 9.3 to 9.8, and the login tests 10.3 to 10.6 (10.6, suspend, needs real hardware; on the VM it never woke).

2. Work that needs no screen (cloud session), in this order:
   a. done: the editor base and `epad` (I will show the EDE 1 `epad` code later as the model for its look);
   b. next, the Writer window: the editor base plus a Markdown preview (`ede::edemark`, `Fl_Help_View`), as described in point 3 of the queue in `docs/STATUS.md`; read the pending items of `base/ede-office-core/CLAUDE.md` first;
   c. done: accessibility (`docs/accessibility.md`).

Guideline for the office tools: spartan, "less is more"; each program does one thing, few dependencies, plain text only.

Also open: points 1, 2, 7, 34 and 38 of `docs/06-vm-problems.md`; what `docs/cleanup.md` lists (add to it what you notice and do not do); in `jreinaleon/fltk`, the layer-shell-in-one-file branch waiting for my review.

Pending, and on hold until I ask: updating the local copies on my laptop.

If I have not said which to start, ask me. My usual way is to run tests and report what fails.

My rules: whatever can be configured must be configurable from a tool, with the settings in SQLite (`docs/databases.md`); do not scatter files over folders; explain things simply. To me: one command per answer, `git --no-pager`, one question at a time.

Building and testing on `ede-sid`:
- Tree `~/ede-work-v2/ede`, installed prefix `~/ede-work-v2/install` (where I test from). `~/ede-work` is the old layout: do not use it.
- Build one module with `tools/build.sh --prefix ~/ede-work-v2/install MODULE` (`--no-deps` for that module alone).
- Headless session: `cd ~/ede-work-v2/build/headless && unshare -c -n ./run.sh ./t.sh` (virtual mouse and keyboard `v/vinput`, screenshots with `grim`; the `t*.sh` there are examples; initial icon positions are random, read them from `desk.log`).
- Compositor: `ctest` with `EDE_VINPUT` set to that `vinput`. Library tests: set `LD_LIBRARY_PATH` to the build folder, or they load the installed library.
- `/tmp` is emptied on reboot: keep worktrees and builds under `~/ede-work-v2/build/`. Once, files of the git repository were left empty after a reboot (recovered from GitHub): run `sync` after committing.
- The login screen runs from `/opt/ede` (root's, `_greetd` cannot read my home): after changing it, ede-core or FLTK, build in `~/ede-work-v2/build/opt/<module>` and `sudo cmake --install` there. Way out if it fails: Ctrl+Alt+F2, `sudo systemctl disable --now greetd`.
- If you run inside the same VM as my session: do not disturb it. A new compositor or desktop needs `sudo reboot` to be seen; a dialog only needs to be opened again.
- My Spanish copy of the pending tests is `~/ede-work/repos/ede/ede-pruebas-pendientes.md`: keep it up to date.

In a cloud session: attach `ede` (and `fltk` only to work on its branches). `ede-web` needs WPE 2.54, which Ubuntu 24.04 does not have: allow `wpewebkit.org` and build it from source (about two hours on four cores). Apt's sdbus-c++ on Ubuntu 24.04 is too old for `ede-core`: build sdbus-c++ 2.x into the prefix first.
