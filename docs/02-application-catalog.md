# EDE Desktop 3.0: Application catalog (KDE / GNOME → EDE)

Planned on 2026-12-08 (updated 2026-12-17, audit). Goal: a **complete** desktop that keeps EDE's minimalist philosophy. Many applications will be **FLTK front ends to command line tools or D-Bus services that already exist**, instead of reimplementing their logic.

## Criteria

- **Priority**: P1 = the desktop cannot be used daily without it; P2 = almost every user misses it; P3 = completes the desktop; P4 = optional or niche.
- **Type**:
  - **Native**: own logic in C++23/FLTK, with edelib.
  - **Front end**: FLTK interface on an existing tool. The tool is run with `Run`/`ede-launch`, or its D-Bus API is used with sdbus-c++. D-Bus or machine-readable output (`--json`, `-t`, IPC) is always preferred over parsing text.
  - **External**: another project's application is used and EDE only sets it as preferred (`ede-preferred-applications`).
- **Effort**: S (days), M (1–3 weeks), L (more than a month).
- **Wayland**: everything must work on the EDE compositor (Wayland only, no Xwayland); there is no X11 support.
- Provisional program names: `ede-<function>` (except those that recover a historical EDE name).

## P1: Essential

| # | Function | KDE | GNOME | EDE today | EDE proposal | Type / backend | Eff. |
|---|---|---|---|---|---|---|---|
| 1 | polkit authentication agent | polkit-kde-agent | (built into gnome-shell) | — (ede-timedate and shutdown need it) | `ede-polkit-agent` | Native on `polkit-agent-1` (libpolkit-agent) | M |
| 2 | File manager | Dolphin | Files (Nautilus) | — | **`ede-files`** (Jose's decision, 2026-12-11): start from EDE's original efiler (see "Code recoverable from the original EDE"); side panel, icons/list, copy/move with progress, XDG trash, open with (edelib MimeType) | Native; mounting with udisks2 (D-Bus) | L (less starting from the original) |
| 3 | Mounting removable devices | (Dolphin + Solid) | (Files + gvfs) | **`ede-removable-media`** (done, 2026-12-23) | Service + applet to notify and eject | D-Bus front end to **udisks2** | M |
| 4 | Text editor | Kate / KWrite | Text Editor | — | `ede-edit` with Fl_Text_Editor: tabs, find/replace, basic highlighting | Native | M |
| 5 | Terminal | Konsole | Console / Ptyxis | external xterm/uxterm | Use **foot** (Wayland) as the default preferred terminal; an own terminal only if decided later | External | S |
| 6 | Network (Wi-Fi, wired, VPN) | Plasma NM | Settings → Network | — (the SNI tray accepts `nm-applet --indicator`) | **`ede-applet-network` and `ede-network-conf`** (done, 2026-12-23) | D-Bus front end to **NetworkManager** (`nmcli` as fallback) | M |
| 7 | Audio mixer | Plasma PA | Settings → Sound | **`ede-mixer`** (2026-12-23) and the volume applet | `ede-mixer`: outputs/inputs, per-application volume | Front end to `pactl` (later the PipeWire API) | M |
| 8 | Displays (resolution, position, scale) | KScreen | Settings → Displays | **`ede-display-conf`** (2026-12-23) | Done: `wlr-output-management` in the compositor, `output.NAME.mode/position/scale` saved. Left: turning a screen off, rotation, mirroring | M |
| 9 | Screenshots | Spectacle | Screenshot (built in) | — | **`ede-screenshot`** (done, 2026-12-23): screen, window, region, delay, copy/save | Front end to **grim + slurp** (+ `wl-copy`) | S |
| 10 | Power, idle and brightness | PowerDevil | Settings → Power | **ede-screensaver-conf** (idle and brightness) and **`ede-applet-brightness`** (done, 2026-12-23) | Done: brightness in the dialog, the panel and the brightness keys | Front end to **swayidle/swaylock** and **brightnessctl** | S |
| 11 | System monitor | System Monitor | System Monitor | CPU and memory applets | **`ede-sysmon`** (done, 2026-12-23): processes (kill, priority), CPU, memory, network, disks | Native on `/proc` | M |
| 12 | PDF and document viewer | Okular | Papers / Document Viewer | — | **`ede-docview`** (done, 2026-12-23): PDF only | Native on **poppler-glib** (MuPDF is AGPL) | M |

## P2: Highly recommended

| # | Function | KDE | GNOME | EDE today | EDE proposal | Type / backend | Eff. |
|---|---|---|---|---|---|---|---|
| 13 | Archive manager | Ark | File Roller | — | `ede-archive`: view, extract, create | Front end to **bsdtar** (libarchive) and `7z` | S |
| 14 | Video player | Dragon / Haruna | Showtime / Videos | — | **`ede-player`** (done, 2026-12-22) | Front end to **mpv** through its JSON IPC | M |
| 15 | Music player | Elisa | Music / Decibels | — | **`ede-music`** (done, 2026-12-22): library, queue and playlists | Front end to **mpd** (`mpc` or the protocol directly) | M |
| 16 | Clipboard with history | Klipper | (extension) | — | **`ede-applet-clipboard`** (done, 2026-12-23) | Front end to **wl-clipboard + cliphist**, over `data-control` in the compositor (08 §7) | S |
| 17 | Bluetooth | Bluedevil | Settings → Bluetooth | — | **`ede-applet-bluetooth` and `ede-bluetooth-conf`** (done, 2026-12-23) | D-Bus front end to **BlueZ** (`base/ede-bluetooth-core`); no `bluetoothctl` fallback | M |
| 18 | Printers | Printer Manager | Settings → Printers | **`ede-printers`** (2026-12-23) | `ede-printers` | Front end to **CUPS** (the libcups API) | M |
| 19 | Menu editor | KMenuEdit | Alacarte / Menu Main | — | `ede-menu-edit` | Native on XdgMenuReader (`ede-menu-core`) and DesktopFile (edelib); done 2026-12-23 | S |
| 20 | Updates and software | Discover | Software | — | **`ede-updates`** (done, 2026-12-23): notify and apply updates; install packages | Front end to **PackageKit** (D-Bus/`pkcon`) or `apt` | M |
| 21 | Disk usage | Filelight | Disk Usage Analyzer | — | `ede-diskusage` | Native (own traversal) or `du` | S |
| 22 | File search | KFind | (Files / Tracker) | — | **`ede-find`** (done, 2026-12-23) | Front end to **plocate** and `find` | S |
| 23 | Appearance | Settings → Appearance | Tweaks | `ede-appearance` (colors, style, font, icons; window frames of the EDE compositor since 8.1.7) | Extend: cursor (`ede-input-conf` already has it) | Native; the compositor reads `decoration.*` from the database | M |
| 24 | Mouse and touchpad | Settings → Mouse | Settings → Mouse | **`ede-input-conf`** (8.1.7: mouse, touchpad and cursor of the EDE compositor) | Integrate into ede-conf | Sends `pointer.*`, `touchpad.*`, `cursor.*` to the compositor through `CompositorSession` | S |
| 25 | Log viewer | KSystemLog | Logs | — | **`ede-logs`** (done, 2026-12-23): filters, search, live view | Front end to **journalctl** `-o json` | S |
| 26 | Calendar | KOrganizer / clock popup | Calendar | **`ede-calendar`** (done, 2026-12-22: month view and events) | Clock popup calendar done (2026-12-23); days with events are not marked in it | Native; iCalendar file | S |

## P3: Complete the desktop

| # | Function | KDE | GNOME | EDE proposal | Type / backend | Eff. |
|---|---|---|---|---|---|---|
| 27 | System information | Info Center | Settings → About | **`ede-sysinfo`** (done, 2026-12-23) | Overview, storage, PCI and USB devices, network | Reads `/proc` and `/sys`, plus `lspci` and `lsusb` | S |
| 28 | Disks and partitions | Partition Manager | Disks | **`ede-disks`** (done, 2026-12-23): partitions, format, resize, check, SMART | D-Bus front end to **udisks2** | L |
| 29 | Password manager and keyring | KWalletManager | Passwords and Keys (Seahorse) | **`ede-passwords`** (done, 2026-12-23): passwords and keyrings; **gnome-keyring** as the Secret Service | Secret Service front end (libsecret) | S |
| 30 | Users | Settings → Users | Settings → Users | **`ede-users`** (done, 2026-12-23): add, delete, passwords, administrators | D-Bus front end to **accountsservice** | M |
| 31 | Character and emoji map | KCharSelect | Characters | **`ede-charmap`** (done, 2026-12-23) | Native (FLTK + fontconfig), data of `unicode-data` and CLDR | S |
| 32 | Font viewer | Font Viewer (KFontView) | Fonts | **`ede-fonts`** (done, 2026-12-23) | Native (FLTK + fontconfig, FreeType, Pango) | S |
| 33 | Screen recorder | Spectacle (video) | (built in) | **In `ede-screenshot`** (done, 2026-12-23) | Front end to **wf-recorder** | S |
| 34 | Color picker | KColorChooser | (extensions) | `ede-colorpicker` | grim + reading the pixel | S |
| 35 | Notes | KNotes | (Notes) | `ede-notes` | Native | S |
| 36 | Clocks, alarms and timers | KClock | Clocks | **`ede-alarms`** (done, 2026-12-23): alarms and timers, opened from the clock popup | Native | S |
| 37 | Scanner | Skanlite | Document Scanner | **`ede-scan`** (done, 2026-12-23): flatbed and feeder, PDF, PNG, JPEG | Front end to **scanimage** (SANE) | S |
| 38 | Remote desktop | KRDC | Connections | **`ede-remote`** (done, 2026-12-23): RDP and VNC, saved connections | RDP through **FreeRDP** (`sdl-freerdp3`); VNC native over **libvncclient** (wlvncc is not in Debian) | S |
| 39 | File comparison | Kompare | Meld (external) | **`ede-diff`** (done, 2026-12-23): two text files side by side, ignore spaces or case, save as patch | Front end to `diff -u` | S |
| 40 | Weather | KWeather | Weather | **`ede-applet-weather`** (done, 2026-12-23): current conditions and four days, place chosen in `ede-weather` | Open-Meteo with `curl` | S |
| 41 | Webcam | Kamoso | Camera (Snapshot) | **`ede-camera`** (done, 2026-12-23): photos with self-timer, videos with sound | V4L2 for the picture, **ffmpeg** for video | M |
| 50 | Word processor | (Calligra Words) | (Writer) | **`ede-writer`** (done, 2026-12-23): documents in Markdown with a preview, CSV tables and charts | Native: `ede-editor-core`, `ede-office-core` (**cmark**, **gnuplot** optional) | M |
| 51 | Spreadsheet | (Calligra Sheets) | (Calc) | **`ede-sheet`** (done, 2026-12-23): tables and formulas in CSV files | Native: `ede-office-core` (`edesheet`) | M |
| 49 | Desktop themes | (global themes) | (themes) | — (scattered: icons in `ede-data`, colors in `ede-settings.conf`, window frames in `decoration.*` of the database) | **PARKED** (Jose, 2026-12-17). `ede-themes` (decision of 2026-12-11) holds the 17 EDE 1.x themes, which are window-manager themes (20×20 XPM buttons and a frame colour), not widget themes; they cannot be applied to FLTK. With the own compositor drawing the decorations, the plan to convert them into labwc themes no longer applies; it is to be redefined when the compositor is in daily use | Data | S–M |

## P4: Optional or niche

| # | Function | KDE | GNOME | Proposal |
|---|---|---|---|---|
| 42 | Disc burning | K3b | Brasero | Front end to `xorriso` (only if requested) |
| 43 | Torrents | KTorrent | (Transmission) | External: Transmission |
| 44 | Firewall | Settings → Firewall | (Gufw) | Front end to `ufw` |
| 45 | Hex editor | Okteta | (GHex) | Native |
| 46 | Dictionary | (KDE dict) | Dictionary | Front end to `dict` |
| 47 | Magnifier and accessibility | KMag, Orca | Magnifier, Orca | Investigate (needs support in the compositor) |
| 48 | Simple games | KPatience, KMines… | Mines, Sudoku… | **`ede-games`** (decision of 2026-12-17): port the original EDE 1.x games to FLTK 1.4 (eCK, eQubix, eCasino, eMastermind, eXBill; `emame` is discarded). No other new games planned |

## Code recoverable from the original EDE

EDE's complete history before git is in **`github.com/edeproject/svn`** ("Copy of old EDE subversion repository with full history. Obsolete."): 9390 commits from September 2002 to June 2016 (Sanel Zukan, Mikko Lahteenmaki, Alexey Parshin, Vedran Ljubovic, Dejan Lekic and others). Folders: `ede`, `edelib` (with trunk, branches and tags), `ede-1.x`, `themes-1.x`, `efltk`, `efiler`, `jam`, `attic` (abandoned window manager, desktop and services), `www`, `art`; 36 branches.

- **`efiler`** → base of the `ede-files` file manager (no. 2), repo `jreinaleon/ede-files` (created 2026-12-11 with its history as `efiler`; renamed on 2026-12-18). About 250 KB of C++ (Vedran Ljubovic, 2006–2008; almost unchanged since 2009): `EDE_FileIconView`, `EDE_FileDetailsView`, `EDE_DirTree`, `EDE_Browser`, `OpenWith`, `Properties`, `fileops`, `filesystem`, `mailcap`. It is built on **FLTK 1.x and edelib**; the X11 parts have to go (`X11/xpm.h`, `FL/x.H` for the icon) and whatever uses removed parts of edelib has to be adapted. The original copyrights are kept.
- **`themes-1.x`** → base of `ede-themes` (no. 49), repo `jreinaleon/ede-themes` (created 2026-12-11 with its history). 17 window decoration themes (title bar and buttons with XPM and a `.theme`): EdeAirlock, EdeBox, EdeDetroit, EdeOpus3, EdeOpusBlue, EdeSmoke, WrongCrack, brux, classic, classic2, eflat, eflat-dark, google, microGUI, oOX, stx, xp. They are window-manager themes of EDE 1 and do not apply to FLTK widgets. Parked (2026-12-17): labwc accepted XPM/PNG buttons, but the own compositor draws its frames itself.
- **`ede-1.x`** (EDE 1.2 on eFLTK) → interface model for rewriting utilities and settings dialogs (menu editor, file search, display, mixer, shortcuts…); the code is not ported as is because eFLTK derives from FLTK 2. It is built and tested in a reference VM: see `05-reference-vms.md`. The games are the exception: they are ported (no. 48).

## External (not reimplemented)

Browser, office (LibreOffice), image editing (GIMP/Krita), messaging and similar. EDE integrates them as preferred applications with correct menu entries.

**Mail (2026-12-22):** Jose asked for an own program, `ede-mail` (IMAP and SMTP accounts, password or OAuth, plain text). Thunderbird, Evolution or Claws Mail can still be chosen as preferred mail reader.

**Browser (decision of 2026-12-09):**
- Default web browser: **Firefox ESR** (in Debian the executable is `firefox-esr`), or whatever `x-www-browser` points to. Chromium as an alternative.
- **Dillo** (FLTK browser without JavaScript; 3.3.0 of April 2026 is the first with FLTK 1.4) as the recommended viewer for the **EDE help**, which is static HTML. It is no good for modern websites: it has no JavaScript, and its plugins (external processes over stdin/stdout) cannot add it.
- Firefox cannot be used as an engine inside an FLTK interface: Gecko cannot be embedded on the desktop (XULRunner abandoned; GeckoView is Android only).
- Pending in `ede-preferred-applications`: update the lists (outdated: Midori, Seamonkey, `firefox` instead of `firefox-esr`) and show only installed programs.

## Very long term

- **EDE's own browser** (`ede-browser`): FLTK interface on **WPE WebKit** (WebKit without a toolkit, designed for Wayland); Servo as an alternative to watch. Jose's decision (2026-12-09): **only in the very long term**, when the desktop is complete.

## Infrastructure these applications require

- **xdg-desktop-portal** with the `-wlr` backend (screenshots, screen sharing) and, long term, an own backend for the file chooser.
- A common **edelib file dialog** for all applications (list view, places, preview); FLTK's is used today. The `ede-files` views can serve here too.
- **MIME associations and "Open with"** (edelib MimeType/DesktopFile) shared by the file manager, the desktop and the viewers.
- **Notifications** (already there) for downloads, mounts, screenshots and updates.
- **ede-conf** as the control center grouping 6–10, 17, 18, 23, 24 and 30.
- Each program with a window has its `.desktop` with the same name as its app_id (the taskbar takes the icon from there).

## Proposed implementation order

1. **1 polkit agent**: services that already exist need it.
2. **5 terminal** (foot as preferred) and **9 screenshots**: very useful for very little effort.
3. **4 text editor** and **13 archives**: needed day to day, and they exercise the edelib file dialog.
4. **3 mounting (udisks2)** and **2 file manager `ede-files`**, starting from the original efiler: first port it as is (build, remove X11, browse, copy, trash, open with) and then extend it.
5. **6 network**, **7 mixer**, **10 power/brightness** and **8 displays** (done), integrated into ede-conf.
6. **11 system monitor**, **12 PDF viewer**, **14 video** and **15 music**.
7. The rest of P2 and then P3 (including **49 `ede-themes`**), depending on what is missed in real use.

## Fit in the repositories

- **One repository per new component** (decision of 2026-12-10): `ede-files`, `ede-themes`, `ede-polkit-agent`, `ede-applet-<name>` for new applets, etc. Each with its `CLAUDE.md` (template in any existing repo), the reusable CI from the `ede` repo and its line in `tools/repos.txt` and `docs/01-repositories.md`.
- If it only needs an FLTK window, no edelib (like ede-calc), so that it works on any desktop.
