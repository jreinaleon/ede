# EDE Desktop 3.0 — State and restart point

Updated at the end of each session (2026-12-31). This file holds **one** restart point; what each component does is in its own `CLAUDE.md`, and the day-by-day record, with what was tried for each change, is in [`STATUS-history.md`](STATUS-history.md) (look there only when you need the detail of one change). Everything here is in English (see `00-guidelines.md`, section 3).

## RESTART POINT (2026-12-31)

### State

- `main` has all the finished work (checked on 2026-12-31, CI green). No work is half done and no branch is waiting to be merged.
- The desktop is built with **FLTK 1.4.3 and EDE's patches** (`base/ede-fltk/patches/`); no FLTK 1.5 (Jose, 2026-12-23).
- The application queue of 2026-12-23 (35 entries) is finished, Writer (`apps/ede-writer`) and the spreadsheet (`apps/ede-sheet`) included.
- Last changes (2026-12-23): toolbars and button icons; manual memory replaced by RAII and the standard library; a data-loss fix in `ede-files` (delete and move through links); the "Panel" settings window (`ede-panel-conf`: applets, edge, width, automatic hiding), 1 to 4 virtual desktops, start menu flush left and an optional drop-down for applets.
- 2026-12-24: `ede-ide` has icons on every toolbar button, Glimmer's command-line options and tabs that can be dragged (test 6.54); since the same day it runs programs in a terminal inside its bottom panel (`ede-term-core`; rebuild with `tools/build.sh ede-ide`, needs `libvterm-dev`).
- 2026-12-24: **EDE has its own terminal**, `apps/ede-terminal`, on the reusable widget `base/ede-term-core` (libvterm: `libvterm-dev` to build), now the default of `preferred.terminal`. Build `ede-core`, `ede-terminal` and `ede-launch` (test 6.55).
- 2026-12-24: `ede-db` (in `ede-core`) lists, checks and changes the keys of the configuration database; their types and limits are in `base/ede-core/data/keys.sql`. **No settings in `.conf` files any more**: theme, preferred programs, idle, keyboard flag, file manager and IDE are keys too; the old files are not imported. Rebuild everything to get it.
- 2026-12-24: submenus and window menus stay on the screen (compositor; the Settings submenu of the start menu went off the bottom). Rebuild `ede-compositor` and restart the session (test 2.13).
- 2026-12-24: locking the screen with a menu open no longer leaves the password field without keyboard (compositor). Same rebuild (test 2.14). If a locker is ever stuck: `pkill -USR1 swaylock` from another console or SSH.
- 2026-12-24: the file manager and the image viewer have toolbars (and a delete bug with `..` is fixed, test 6.53).
- 2026-12-24 and 31: the quick launch of the panel is listed right after the menu button (`ede-panel-conf`, test 3.20). A saved list keeps its order: move it with "Move up".
- 2026-12-25: the panel took seconds to appear where BlueZ is installed and there is no adapter; the Bluetooth applet no longer waits for it (measured headless with a stand-in BlueZ, not on `ede-sid`; test 3.21). Rebuild `ede-applet-bluetooth`.
- 2026-12-25: rounded corners are options of "Appearance", off by default: buttons and fields, menus, popup windows, panel bar (`theme.rounded*`) and window frames (`decoration.rounded`, in the compositor). Rebuild everything with `tools/build-all.sh`, then `ede-compositor` (test 5.23).
- 2026-12-25: automated run of what needs no screen (all `ctest` pass; `tools/smoke-test.sh` starts 79 programs with no crash, `ede-web` included, built on WPE 2.54.6 and tried headless; the scripts are in `tools/test/`, the built WPE in the branch `claude/wpe-binary`; the `.deb` installs on a clean Ubuntu 26.10). Fixed: `ede-files` forgot "Open with" choices and hung on a mailcap entry, paths with spaces, the copy of a looping link; `run_sync()` with a killed program; `create_new()` for a directory entry; the X11 leftovers (xterm in the menu and in `ede-files`). Rebuild everything. The short list of what to try by hand is at the top of [`pending-tests.md`](pending-tests.md).
- 2026-12-25 and 26: there is a **live CD/USB image** (`tools/live/`: `build-iso.sh` on Debian sid, plus `vm-setup.sh` and `vm-run.sh` to try it in QEMU) and a developer variant (`--dev`: build tools, the repository, `ede-persist` to keep changes on the stick, Claude Code installed at the first start with a network). The workflow "Live ISO" (run by hand, by Jose) builds and publishes both as pre-releases: `live-2026-12-26-2` and `live-dev-2026-12-26-3`. Both variants were booted in QEMU when built in the cloud; **the published builds have not been booted**, and none was tried on a real computer or in VirtualBox.
- 2026-12-31: every file type opens with the EDE program by default (`ede-mimeapps.list` of `ede-launch`; `ede-files` and the desktop use it); default browser `ede-web`, mail `ede-mail`. Rebuild `ede-core`, `ede-launch`, `ede-files`, `ede-image-view`, `ede-player` (test 6.56).
- **Almost none of the work since 2026-12-21 has been seen on the real screen.** It was tried headless in cloud sessions. Each entry of the history says what was not tried.
- 2026-12-31: the screen lock speaks the user's language: `ede-swaylock` (swaylock with a translation patch, `session/ede-screen-lock/swaylock/`). Build `ede-screen-lock`; it needs `libpam0g-dev` (test 2.15).
- 2026-12-31: passwords of keyrings (create, unlock) are asked by EDE's own window, `session/ede-keyring-prompt`, instead of GNOME's. Install `libgcr-4-dev`, build `ede-keyring-prompt` and `ede-session`, log out and in (test 6.57).
- 2026-12-31: panel fixes (test 3.22): "Move up" in the panel settings goes past applets the panel does not show; desktop icons stay out from under a top panel; applet popups open below it and close before the panel's menu opens; the keyboard and shortcuts windows open centred; menus do not cover a narrow or self-hiding panel.
- 2026-12-31: also confirmation dialogs sized to their contents, the start menu button redrawn when the menu closes, a wider area outside window frames to resize by, drag cursor and drag icon in `ede-files`, every file of the Desktop folder shown on the desktop, FLTK patches 0012 to 0014.
- 2027-01-01: the strip a self-hiding panel leaves has its own thickness and colour (`panel.hidden_size`, `panel.hidden_color`, in "Panel settings", "Position"; 4 px of dark blue by default); built and installed on `ede-sid`, test 3.15 goes on.
- 2027-01-02: **native install next to Linux Mint** (`tools/native/`, run from the running Mint: Debian sid, EDE in `/opt/ede`, Claude Code). Tried in the cloud on a disk image from Ubuntu 24.04 (install, second run, boot in QEMU, login, desktop); **not yet run on the laptop**, nor with Mint's GRUB, Wi-Fi or a real NVMe disk. Secure Boot must be off.
- **Tests on `ede-sid` with Jose (2026-12-31):** 3.13, 3.14, 10.3 and 10.4 passed. Next: 3.15 (automatic hiding), step 1: "Panel settings", "Position", tick hiding, "Apply" and close. Pull `main` and build first: the fixes above came after the last build tested.

### What is missing

**1. Real-screen tests (Jose), the main thing.** Start with the short list at the top of [`pending-tests.md`](pending-tests.md) (by risk), then the rest; the live images are its "Live USB" section. On `ede-sid`, first pull `main` in `~/ede-work-v2/ede`, then:

1. `tools/build-all.sh --deps --prefix ~/ede-work-v2/install` (every component in `tools/repos.txt`, FLTK included, and the new packages);
2. `tools/build.sh --prefix ~/ede-work-v2/install ede-compositor` (the compositor is in another list);
3. log out and in. The login screen runs from `/opt/ede` and needs its own build.

A user database with its own list of panel applets does not get the new ones: tick them in the "Panel" settings.

**2. Known gaps in the code**

- `ede-web` was checked headless with WPE 2.54.6 built from source (2026-12-25); with Debian's WPE it has been built but never tried.
- The whole desktop builds on Debian sid (the "Live ISO" workflow, 2026-12-26, FLTK and compositor included); the automatic tests were last run on Ubuntu 26.10 (2026-12-25, all pass), not on sid.
- No sound has been heard (music, video, alarms, Orca); several programs never met real hardware (printer, scanner, camera, Wi-Fi, Bluetooth, backlight).
- Accessibility limits: [`accessibility.md`](accessibility.md). Limits of each program: its `CLAUDE.md`, "Pending".

**3. Work that needs no screen** (cloud sessions)

- [`cleanup.md`](cleanup.md), which includes real faults noticed in `ede-files` and `edelib`.
- Points 1, 2, 7, 34 and 38 of [`06-vm-problems.md`](06-vm-problems.md).
- Catalogue ([`02-application-catalog.md`](02-application-catalog.md)): only the optional entries 42 to 46 are not started; the desktop themes (49) are parked.

**4. Waiting for Jose** (nothing else is blocked by these)

- Register the OAuth client IDs for Google and Microsoft (`apps/ede-mail/CLAUDE.md`).
- Show the EDE 1 `epad` code, the model for the look of `epad`.
- Decide which layer-shell branch of `jreinaleon/fltk` to offer upstream after Manolo's review of 2026-12-29: `claude/layer-shell-own-registry` (his first proposal) or `claude/layer-shell-window-driver` (both); `claude/layer-shell-single-file` was sent on 2026-12-22. Both exist on the current FLTK `master` too (`…-master`; the window-driver one passed Jose's test on the VM on 2026-12-31). A fix for a FLTK `master` bug with fractional scaling is in `claude/fractional-scale-buffer-scale`, not reported.
- Updating the local copies on his laptop: on hold until he asks.
- Licences still open: `ede-data`, `ede-fltk`, `ede-themes`, `ede-files`.

### Branches

Many old `claude/*` branches remain on GitHub, and deleting them is Jose's. On 2026-12-30 every finished work was in `main`. The only ones with a commit of their own are `claude/submenu-fit` (replaced by the fix in `main`), `claude/fix-next-session-prompt`, `claude/next-session-prompt-2`, `claude/next-session-prompt-3` and `claude/menu-fltk14-audit` (old documents, superseded), and `claude/wpe-binary`, which **must be kept**: it stores the built WPE that `tools/test/wpe-restore.sh` uses. Do not delete `ede-core/master`, `ede-core/claude/C01-deps`, `ede-core/claude/C15-wayland` or `ede-core/claude/split-prep` (history of the monolithic `ede-core`).

### How to resume

- The tree on `ede-sid` (host `debian-ede`) is `~/ede-work-v2/ede`, the install prefix `~/ede-work-v2/install` and the builds `~/ede-work-v2/build`; `~/ede-work` is the old layout, do not use it for new work. A session runs inside the VM or reaches it with `ssh ede-sid`. Commit identity: `rules/workflow.md`; the VM has GitHub credentials.
- **Headless test**: `WLR_BACKENDS=headless WLR_RENDERER=pixman ede-compositor/build/ede-compositor --test-protocols`; `vinput` (from `tools/cloud/vinput.c`, built with `wayland-scanner` to `~/ede-work/test/vinput`; FIFO + `1280 720`) sends mouse and keyboard; `grim` takes screenshots; environment `XDG_RUNTIME_DIR=/run/user/1000` (or a private directory), `WAYLAND_DISPLAY=wayland-0`, `LD_LIBRARY_PATH` and `XDG_DATA_DIRS` with the prefix, a disposable `XDG_CONFIG_HOME`, and for the start menu `XDG_CONFIG_DIRS=<prefix>/etc/xdg` and `XDG_MENU_PREFIX=ede-`. `ctest --test-dir ede-compositor/build` runs the suite. Outputs can be unplugged with `output-remove NAME` and `output-add` through the IPC (only with `--test-protocols`).
- **Session on `ede-sid` (2026-12-24)**: run by greetd, not by the tty1 autologin described next. Restart it with `sudo systemctl restart greetd`, which ends at the login screen (autologin applies only at boot).
- **Autologin (2026-12-20, replaced by greetd on `ede-sid`)**: `ede-sid` logs `jose` in on tty1 at boot and starts `startede-compositor` from `~/ede-work-v2/install` (set with `tools/autologin.sh --prefix ~/ede-work-v2/install`; undo with `tools/autologin.sh --remove`). Logging out of EDE leaves a shell on tty1; SSH and the other consoles are not affected.
- **Real screen**: the launch command, the ways out and the `polkitd` requirement are in the Tests section of `ede-compositor/CLAUDE.md`.
- The compositor is the base of the desktop from now on; the labwc session (`ede-session`) stays as it was.
