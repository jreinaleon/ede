# EDE Desktop 3.0: Repositories

One public repository per component under `github.com/jreinaleon` (decision of 2026-12-10). Each has its own `CLAUDE.md` with description, dependencies, specification, pending work and tests. The build order is in `tools/repos.txt`; `tools/build-all.sh` builds everything at once.

The restart point is in [`STATUS.md`](STATUS.md).

## Base

| Repo | Contents | Depends on |
|---|---|---|
| `ede` | meta: these documents, `build-all.sh`, `make-deb.sh`, reusable CI workflow, general manual | — |
| `ede-files` | file manager, from the original efiler (ported to CMake, FLTK 1.4 and Wayland on 2026-12-19; program `ede-files` since 2026-12-20, was `efiler`; start menu entry in Accessories; `ede-launch` opens folders with it by default) | ede-core |
| `ede-themes` | the 17 window-manager themes of EDE 1.x (20×20 XPM and a frame colour); **parked** (2026-12-17); it has a `CLAUDE.md`, a README and a CI that only checks the structure of the data; commented out in `tools/repos.txt` | — |
| `ede-fltk` | Wayland-only FLTK 1.4.3 + patches 0001–0006 + `build-fltk.sh` | — |
| `ede-core` | the shared edelib (core, GUI, D-Bus) and the `ede-core` CMake package with the common rules (`ede_program`, `ede_manual`, `ede_wayland_protocol`…) | ede-fltk |
| `ede-office-core` | libraries of the office tools (used by `ede-writer` and `ede-sheet`): CSV and formulas, Markdown to HTML with CSV tables and charts; `edesheet-eval` | ede-core (CMake rules), cmark |
| `ede-editor-core` | base of the text editors (`ede-ide`, `epad`, Writer): document, editor widget, find bar, highlighting; static library `ede::editor` | ede-core |
| `ede-term-core` | the terminal widget (`ede-terminal`, the IDE); static library `ede::term` | ede-core, libvterm |
| `ede-network-core` | NetworkManager client on D-Bus (static library `ede::nmclient`, new 2026-12-23) | ede-core |
| `ede-menu-core` | reader of the XDG menu (static library `ede::menu`, new 2026-12-23) | ede-core |
| `ede-bluetooth-core` | BlueZ client and pairing agent on D-Bus (static library `ede::bluez`, new 2026-12-23) | ede-core |
| `ede-data` | edeneu icon themes, wallpapers, MIME types, themes | ede-core |
| `ede-session` | sessions: `startede-compositor` (own compositor), `ede-session-autostart`, wayland-sessions entries; and, **frozen** (not maintained), for labwc `startede-labwc`, autostart, `rc.xml`, theme | ede-core (at run time: desktop, panel, notifications) |

## Programs

| Repo | What it is |
|---|---|
| `ede-about` | About EDE |
| `ede-appearance` | appearance (colors, style, font, icons) |
| `ede-autostart` | XDG autostart |
| `ede-bug-tools` | ede-crasher and ede-bug-report |
| `ede-calc` | calculator (FLTK only, no edelib) |
| `ede-conf` | control center |
| `ede-desktop` | desktop (background layer) and default links |
| `ede-desktop-conf` | wallpaper and desktop icons |
| `ede-dialog` | dialogs for scripts |
| `ede-help` | opens the help in the browser |
| `ede-ide` | code editor with build commands, inspired by Glimmer (formerly `ede-glimmer`; FLTK, edelib optional) |
| `epad` | plain text editor (FLTK, `ede-editor-core`) |
| `ede-writer` | Writer: documents in Markdown with a preview (new 2026-12-23); ede-editor-core, ede-office-core, gnuplot optional |
| `ede-sheet` | spreadsheet: tables and formulas in CSV files (new 2026-12-23); ede-editor-core, ede-office-core |
| `ede-image-view` | image viewer |
| `ede-accessibility-conf` | screen reader (Orca), accessibility keys and magnifier |
| `ede-panel-conf` | panel settings: applets, order, edge, width, automatic hiding (new 2026-12-23) |
| `ede-mixer` | audio mixer: outputs, inputs, per-program volume (pactl) (new 2026-12-23) |
| `ede-sysinfo` | system information: computer, storage, devices, network (lspci, lsusb; new 2026-12-23) |
| `ede-printers` | printers, print jobs and adding a printer (CUPS; new 2026-12-23) |
| `ede-users` | user accounts: a front end of accountsservice (new 2026-12-23) |
| `ede-input-conf` | mouse, touchpad and cursor of the EDE compositor (new in 8.1.7) |
| `ede-display-conf` | resolution, position and scale of the screens (`wlr-output-management`) |
| `ede-network-conf` | network connections: Wi-Fi, wired, VPN (NetworkManager; new 2026-12-23); ede-network-core |
| `ede-bluetooth-conf` | Bluetooth devices: pairing and connecting (BlueZ; new 2026-12-23); ede-bluetooth-core |
| `ede-keyboard-conf` | keyboard layout (compositor settings, or the labwc environment) |
| `ede-launch` | launcher and D-Bus launch service |
| `ede-notify-daemon` | notifications (layers) |
| `ede-paint` | paint program in the style of Windows 98 (new 2026-12-22) |
| `ede-calendar` | calendar on an iCalendar file (new 2026-12-22) |
| `ede-camera` | camera: photos (V4L2) and videos (ffmpeg) (new 2026-12-23) |
| `ede-mail` | mail, IMAP and SMTP (new 2026-12-22); ede-editor-core, ede-office-core, GMime, libcurl, OpenSSL, libsecret optional |
| `ede-music` | music player, front end of mpd (new 2026-12-22) |
| `ede-player` | video player, front end of mpv (new 2026-12-22) |
| `ede-screenshot` | screenshots and screen recording, front end of grim, slurp and wf-recorder (new 2026-12-23) |
| `ede-sysmon` | system monitor: processes, processor, memory, network and disks, read from /proc (new 2026-12-23) |
| `ede-docview` | PDF viewer on poppler-glib (new 2026-12-23) |
| `ede-archive` | archive manager, front end of bsdtar and 7z (new 2026-12-23) |
| `ede-diskusage` | disk usage analyzer: what takes the space of a folder or disk (new 2026-12-23) |
| `ede-disks` | disks and partitions: a front end of udisks2 (new 2026-12-23) |
| `ede-passwords` | saved passwords and keyrings: a front end of the Secret Service (libsecret) (new 2026-12-23) |
| `ede-find` | file search: front end to plocate and find (new 2026-12-23) |
| `ede-charmap` | character and emoji map (unicode-data, CLDR, fontconfig; new 2026-12-23) |
| `ede-colorpicker` | colour picker: grim and slurp (new 2026-12-23) |
| `ede-alarms` | alarms and timers (new 2026-12-23) |
| `ede-notes` | notes: short texts saved as they are written (new 2026-12-23) |
| `ede-fonts` | font viewer (fontconfig, FreeType, Pango; new 2026-12-23) |
| `ede-scan` | scanner: a front end of scanimage (SANE), saves PDF, PNG and JPEG (new 2026-12-23) |
| `ede-remote` | remote desktop: RDP through FreeRDP, VNC in its own window over libvncclient (new 2026-12-23) |
| `ede-menu-edit` | menu editor: hide, edit, move and add programs of the menu (new 2026-12-23); ede-menu-core |
| `ede-diff` | file comparison: two text files side by side, a front end of diff (new 2026-12-23) |
| `ede-terminal` | terminal with tabs (new 2026-12-24); ede-term-core |
| `ede-logs` | log viewer: a front end of journalctl with filters, search and a live view (new 2026-12-23) |
| `ede-preferred-applications` | preferred applications |
| `ede-screen-lock` | locking and idle (swaylock, swayidle, `ede-output-power`) |
| `ede-screensaver-conf` | idle settings |
| `ede-shortcuts-conf` | keyboard shortcuts of the EDE compositor (new in 8.1.7) |
| `ede-greeter` | graphical login for greetd and its settings tool |
| `ede-polkit-agent` | authentication agent of polkit (password dialog) |
| `ede-keyring-prompt` | password dialog of the keyrings, instead of gcr-prompter (new 2026-12-31); libgcr-4 |
| `ede-removable-media` | removable devices (udisks2): background program and panel applet |
| `ede-updates` | software updates and installation (PackageKit): window, background check and panel applet (new 2026-12-23) |
| `ede-shutdown` | log out, shut down, restart (logind) |
| `ede-timedate` | date, time and time zone (timedated) |
| `ede-tip` | tips of the day |
| `ede-web` | web browser on WPE WebKit 2.54 (new 2026-12-22) |

## Panel and applets

`ede-panel` (top layer, applet loading, Hider) installs the **applet SDK**: `Applet.h`, `AppletHover.h` and `find_package(ede-panel-sdk 3.0)` with `ede_panel_applet()`. Applets use nothing else from the panel.

| Repo | What it is |
|---|---|
| `ede-applet-battery-monitor` | battery (UPower) |
| `ede-applet-clock` | clock |
| `ede-applet-cpu-monitor` | CPU |
| `ede-applet-keyboard-layout` | keyboard layout (kbflags flags) |
| `ede-applet-mem-monitor` | memory |
| `ede-applet-network` | network state and menu (NetworkManager); ede-network-core |
| `ede-applet-bluetooth` | Bluetooth switch and paired devices (BlueZ); ede-bluetooth-core |
| `ede-applet-pager` | workspaces (ext-workspace-v1) |
| `ede-applet-quick-launch` | quick run |
| `ede-applet-start-menu` | XDG start menu and its `ede-applications.menu`; ede-menu-core |
| `ede-applet-system-tray` | StatusNotifierItem tray |
| `ede-applet-taskbar` | taskbar (wlr-foreign-toplevel) |
| `ede-applet-volume` | volume (wpctl/pactl) |
| `ede-applet-brightness` | screen brightness (brightnessctl); hidden with no backlight (new 2026-12-23) |
| `ede-applet-clipboard` | clipboard history (wl-clipboard and cliphist, over data-control) (new 2026-12-23) |
| `ede-applet-weather` | weather of one place (Open-Meteo, through curl) and its dialog `ede-weather` (new 2026-12-23) |

## Games

| Repo | Contents |
|---|---|
| `ede-games` | games for EDE: the original EDE 1.x games ported from eFLTK to FLTK 1.4 (eCK, eQubix, eCasino with Klondike solitaire, eMastermind, eXBill) and the new ones (eMines, eSudoku, eChess). Needs only FLTK 1.4 (`ede-fltk`), not `ede-core`. Each game installs a `.desktop` file with the `Game` category, so it shows in the Games submenu of the start menu. `emame` (a front end for the obsolete `xmame`) was discarded on 2026-12-17 but its folder is kept in the tree for now (decision of 2026-12-19) |

Listed in `tools/repos.txt` right after `ede-fltk` (since 2026-12-20), so `build-all.sh` and `make-deb.sh` build and install it.

## Repositories for Debian sid (separate list)

Listed in `tools/repos-next.txt`, outside `repos.txt` (`build-all.sh` and the component CI do not read it).

| Repo | Contents |
|---|---|
| `ede-compositor` | EDE's own compositor on wlroots 0.20, in C23 (plan in `08-compositor.md`); its own CI on `debian:sid` |

## Remaining couplings (goal: each component depends only on edelib)

- Applets → panel SDK (unavoidable, but only headers and one CMake function).
- At run time: `ede-session` starts the desktop, panel and notifications; the clock opens `ede-timedate`; quick-launch, help and preferred-applications use `ede-launch`; ede-launch calls `ede-crasher`. These are run-time dependencies by program name, not build dependencies.
- `ede-desktop` uses the default wallpaper from `ede-data`.
- Shared `org.equinoxproject.*` D-Bus names (launcher, shutdown).

## CI

Each repository calls `jreinaleon/ede/.github/workflows/component.yml@main` (Debian sid, since 2026-12-17: builds ede-fltk, ede-core and, for applets, ede-panel, then the component, with its tests if it has any). `ede-fltk` and `ede-core` have their own CI. `ede-compositor` has its own CI on `debian:sid` (it needs wlroots 0.20) and does not use this workflow. The packages the CI installs are those of `tools/deps-build.txt`.
