# Prompt for the next session (rewritten 2026-12-21, after the graphical login)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor, Wayland, patched FLTK 1.4, C++23).

The current tree is `~/ede-work-v2/ede` on the VM `ede-sid` (one repository, the components are folders); `~/ede-work/repos/*` is stale. Read its `CLAUDE.md`, `docs/rules/`, `docs/STATUS.md`, `docs/pending-tests.md` and the `CLAUDE.md` of the component you work in. Do not read `docs/for-jose/`.

State (2026-12-21): `main` has everything, pushed; no branch is waiting. The last session merged the graphical login (greetd, `session/ede-greeter`), EDE's polkit agent (`session/ede-polkit-agent`), FLTK's file chooser for every program, translations loading again and the settings centre listing all its tools. Passed on the real screen: login, log out, saving the login screen settings with the password.

Open: the login tests 10.3 to 10.6 (10.6, suspend, needs real hardware; on the VM it froze); the tests of `docs/pending-tests.md` from 5.5 on (plus 2.9, 2.10, 3.5, 3.9, 3.10); points 1, 2, 7, 34 and 38 of `docs/06-vm-problems.md`; what `docs/cleanup.md` lists (add to it what you notice and do not do); the databases are listed in `docs/databases.md`. Ask me which one to start; my usual way is to run tests and report what fails. My Spanish copy of the pending tests is `~/ede-work/repos/ede/ede-pruebas-pendientes.md`: keep it up to date.

My rules from that session: whatever can be configured must be configurable from a tool, with the settings in SQLite; do not scatter files over folders; explain things simply.

How it is built and tested on `ede-sid`:
- Installed prefix, where I test from: `~/ede-work-v2/install`. Build one component with CMake and `-DCMAKE_PREFIX_PATH`, `-DCMAKE_INSTALL_PREFIX` and `PKG_CONFIG_PATH` pointing there; FLTK with `base/ede-fltk/build-fltk.sh`. `tools/repos.txt` does not list `ede-compositor`: build it with CMake directly.
- Headless session: `cd ~/ede-work-v2/build/headless && unshare -c -n ./run.sh ./t.sh` (virtual mouse and keyboard `v/vinput`, screenshots with `grim`; the `t*.sh` there are examples; initial icon positions are random, read them from `desk.log`).
- Compositor: `ctest` with `EDE_VINPUT` set to that `vinput`. Library tests: set `LD_LIBRARY_PATH` to the build folder, or they load the installed library.
- `/tmp` is emptied on reboot: keep worktrees and builds under `~/ede-work-v2/build/`. Once, files of the git repository were left empty after a reboot (recovered from GitHub): run `sync` after committing.
- The login screen runs from `/opt/ede` (root's, `_greetd` cannot read my home): after changing it, ede-core or FLTK, build in `~/ede-work-v2/build/opt/<module>` and `sudo cmake --install` there. Way out if it fails: Ctrl+Alt+F2, `sudo systemctl disable --now greetd`.
- You run inside the same VM as my session: do not disturb it. A new compositor or desktop needs `sudo reboot` to be seen; a dialog only needs to be opened again.

To me: one command per answer, `git --no-pager`, one question at a time.
