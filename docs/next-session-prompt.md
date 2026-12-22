# Prompt for the next session (rewritten 2026-12-22, after the cloud run)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own compositor, Wayland, patched FLTK 1.4, C++23).

The current tree is `~/ede-work-v2/ede` on the VM `ede-sid` (one repository, the components are folders); `~/ede-work/repos/*` is stale. Read its `CLAUDE.md`, `docs/rules/`, `docs/STATUS.md`, `docs/pending-tests.md` and the `CLAUDE.md` of the component you work in. Do not read `docs/for-jose/`.

State (2026-12-21, evening): `main` has all the work on this repository. Last merged: the graphical login (greetd, `session/ede-greeter`), EDE's polkit agent, and the Spanish translation of the whole desktop, terminal messages included. The compositor stays in English. New texts go inside `_()`; a translation is only extracting them (`make potfile`) and translating them in `es.po` (`.desktop` names are translated in the file itself).

The translation is NOT installed on `ede-sid` yet: pull `main` and rebuild into `~/ede-work-v2/install` (and into `/opt/ede` for the login screen) before testing. Then look for wrong wording and cut texts, above all in the panel and its applets, which were never seen translated.

Open: the tests of `docs/pending-tests.md` from 5.7 on (plus 5.17, left-handed and the cursor theme fix, and 2.9, 2.10, 3.5, 3.9, 3.10); the login tests 10.3 to 10.6 (10.6, suspend, needs real hardware; on the VM it froze); points 1, 2, 7, 34 and 38 of `docs/06-vm-problems.md`; what `docs/cleanup.md` lists (add to it what you notice and do not do); the databases are listed in `docs/databases.md`. Ask me which one to start; my usual way is to run tests and report what fails.

State (2026-12-22): there is also a work queue that needs no screen (common editor base and `epad`, Writer, sticky/slow/bounce keys); read the restart point of `docs/STATUS.md`. The Calc engine and the Writer core are in `base/ede-office-core` (no window yet); building it on `ede-sid` needs `libcmark-dev`, and `gnuplot-nox` for the charts. Two FLTK branches in `jreinaleon/fltk` (layer-shell in one file, AccessKit prototype) wait for my review. A cloud session needs `ede` and, for FLTK, `fltk` attached; the components are folders of `ede`, so no component repository is needed. My Spanish copy of the pending tests is `~/ede-work/repos/ede/ede-pruebas-pendientes.md`: keep it up to date.

My rules from that session: whatever can be configured must be configurable from a tool, with the settings in SQLite; do not scatter files over folders; explain things simply.

How it is built and tested on `ede-sid`:
- Installed prefix, where I test from: `~/ede-work-v2/install`. Build one component with CMake and `-DCMAKE_PREFIX_PATH`, `-DCMAKE_INSTALL_PREFIX` and `PKG_CONFIG_PATH` pointing there; FLTK with `base/ede-fltk/build-fltk.sh`. `tools/repos.txt` does not list `ede-compositor`: build it with CMake directly.
- Headless session: `cd ~/ede-work-v2/build/headless && unshare -c -n ./run.sh ./t.sh` (virtual mouse and keyboard `v/vinput`, screenshots with `grim`; the `t*.sh` there are examples; initial icon positions are random, read them from `desk.log`).
- Compositor: `ctest` with `EDE_VINPUT` set to that `vinput`. Library tests: set `LD_LIBRARY_PATH` to the build folder, or they load the installed library.
- `/tmp` is emptied on reboot: keep worktrees and builds under `~/ede-work-v2/build/`. Once, files of the git repository were left empty after a reboot (recovered from GitHub): run `sync` after committing.
- The login screen runs from `/opt/ede` (root's, `_greetd` cannot read my home): after changing it, ede-core or FLTK, build in `~/ede-work-v2/build/opt/<module>` and `sudo cmake --install` there. Way out if it fails: Ctrl+Alt+F2, `sudo systemctl disable --now greetd`.
- If you run inside the same VM as my session: do not disturb it. A new compositor or desktop needs `sudo reboot` to be seen; a dialog only needs to be opened again.

To me: one command per answer, `git --no-pager`, one question at a time.
