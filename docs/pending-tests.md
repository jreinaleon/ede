# Pending real-screen tests (EDE 3.0, VM ede-sid)

Collected on 2026-12-20 from `docs/STATUS.md`, the `CLAUDE.md` of each component, `docs/accessibility.md` and the commits merged that day. One list for Jose, grouped by area. When a test passes, tick it here and in the component's `CLAUDE.md`; when it fails, the fix goes on a `claude/<topic>` branch. Jose has a Spanish copy of this list outside the repository.

**Marks**
- **[VM]**: already checked by Claude on `ede-sid` without the screen (headless compositor, `grim` captures, menu dump). Jose still has to look at it.
- **[Jose]**: can only be checked by looking at the screen with a real mouse and keyboard. Nobody has seen it yet.
- **[Other thread]**: work in progress; test once it is merged.

## Start here: short list (2026-12-25)

One command builds everything first, on `ede-sid`:

```
cd ~/ede-work-v2/ede && git pull && tools/build-all.sh --deps --prefix ~/ede-work-v2/install && tools/build.sh --prefix ~/ede-work-v2/install ede-compositor
```

Then log out and in. In this order:

1. **Can lose data:** 6.12 and 6.49 (`ede-files`, the USB stick and drag and drop), 6.33 (`ede-disks`, only on a stick you can erase), 6.24 (`ede-archive`, extracting onto existing files), 6.39 (`ede-notes`), 6.35 (`ede-passwords`), 5.21 (`ede-users`), 5.22 (settings kept after logging in again).
2. **Can leave you outside the session:** 2.14 (lock with a menu open), 10.3 and 10.4 (login screen), 5.13 (screen lock settings), 5.19 (screens), 5.17 (left-handed).
3. **Panel:** 3.15 to 3.22 (3.13 and 3.14 passed).
4. **Look and keyboard:** 5.23 (rounded corners), 8.3 (Spanish keyboard), 9.3 to 9.8 (accessibility).
5. **Needs hardware:** sound (6.15, 6.16, 6.40), printer (5.20), scanner (6.41), camera (6.45), Wi-Fi (11.3), Bluetooth (12), backlight (6.21), USB stick (6.19).

## Checked automatically (2026-12-25, cloud, Ubuntu 26.10, headless)

Not seen on a real screen. Built from `main`; the scripts are in [`tools/test/`](../tools/test/README.md).

- Every automatic test of every component passes (`ctest`, the compositor's included).
- `ede-web` on WPE 2.54.6: local pages load and run scripts, a form is typed in, links, a download, a bookmark, back and history work, a video plays, and `https://github.com/` opens (part of 6.18; no sound, no accents).
- `tools/smoke-test.sh`: 79 programs start on a headless `ede-compositor` in Spanish and none crashes (it does not check what they do).
- `ede-files`, driven with a virtual mouse and keyboard: deleting a folder with a link inside leaves the linked folder's files; deleting a link removes the link alone; Delete on `..` does nothing; a folder moved with Cut and Paste arrives whole (parts of 6.49 and 6.53).
- `ede-db`: refuses a value of the wrong type and an unknown key; `unset` returns the default (part of 5.22).
- 2.9: the `.deb` built by `tools/make-deb.sh` installs on a clean system and `startede-compositor` shows the desktop and the panel (no display manager tried).

## Live USB (2026-12-25)

- [ ] **Live image** [Jose or testers]: build it with `tools/live/build-iso.sh --deps` (see [`tools/live/README.md`](../tools/live/README.md)) and boot it in VirtualBox and from a USB stick on a real computer: desktop in Spanish, sound, network and Wi-Fi, web browser with a real site, log out and in.

- [ ] **Developer live on the 8 GB stick** [Jose]: write `ede-live-dev-amd64.iso` to it, boot, `sudo ede-persist`, restart; a file made then is there after another restart. With a network, `claude` installs itself and signs in; `tools/build.sh` builds a module.

## How to report a failure

1. Write in the thread the number of the test (for example "3.4 fails"), what was done and what was seen instead of the expected result.
2. If something looks wrong, take a capture from `foot`: `grim ~/fail-3.4.png`.
3. For the compositor or the session, the log is `~/.local/state/ede/compositor.log`.
4. If a program exits by itself, start it from `foot` and copy what it prints.

## 0. Before starting

- The session of `ede-sid` is run by greetd: it logs in by itself at boot; `sudo systemctl restart greetd` ends it and leaves the login screen (2026-12-24). The commands below are typed in `foot` inside EDE.
- `ede-sid` has **no web browser** (no `firefox`, no `x-www-browser`). Tests 1.5, 1.7, 6.3 and 6.4 need one: `sudo apt install firefox-esr`.
- `swaylock`, `swayidle`, `wlopm`, `grim`, `polkitd` and `adwaita-icon-theme` are installed. There is **no polkit agent** and no `orca`.
- Safeguard keys (exit, console switch): send them from the VirtualBox menu (Input > Keyboard) if they clash with the host.

## 1. Compositor: phase 8.1.6 (lock, idle, scale)

**Passed on the real screen (Jose, 2026-12-20): all seven.** Also passes the headless tests **[VM]**.

- [x] **1.1 Primary selection** [Jose]: select text in one `foot` and paste it with the middle button in another `foot`. (FLTK programs have no primary selection on Wayland; known.)
- [x] **1.2 Lock with swaylock** [Jose]: run `swaylock`. The screen is covered; typing the password and Enter brings the windows back. While locked, Ctrl+Alt+Shift+F2 switches console and on return it is still locked.
- [x] **1.3 Idle** [Jose]: `swayidle -w timeout 5 'echo idle' resume 'echo resumed'`. After 5 s untouched it prints `idle`; moving the mouse prints `resumed`.
- [x] **1.4 Output off and on** [Jose]: `ede-output-power --off` turns the screen off; `ede-output-power --on` (or moving the mouse with `ede-idle` running) turns it on.
- [x] **1.5 Idle inhibitor** [Jose] (needs a browser): with the `swayidle` of 1.3 running, play a video in Firefox; it must not print `idle` while it plays.
- [x] **1.6 Fractional scale** [Jose]: `python3 ~/ede-work-v2/ede/compositor/ede-compositor/tests/ipc_client.py $XDG_RUNTIME_DIR/ede-compositor-wayland-0.sock send "set output.Virtual-1.scale 1.5"`. Window frames stay sharp and their buttons keep working. Go back with `scale 1`.
- [x] **1.7 Cursor shapes and activation** [Jose] (needs a browser): in Firefox the cursor changes (text over a field, hand over a link); opening a link from another program brings Firefox forward.

**Report of 2026-12-21:** Jose ran the list up to 5.4, and 5.5 and 5.6 passed after it (the pointer speed only shows with VirtualBox mouse integration off); 5.7 is next. 2.4 (log) and 2.7 were checked by Claude in `compositor.log` of that day: no applier error, only DRM "busy" and libinput lag messages of the VM.

## 2. Compositor and session: phase 8.1.7

Passes the headless tests **[VM]**. Real screen (Jose, 2026-12-21): the ticked ones pass.

- [x] **2.1 Panel popups** [Jose]: the start menu opens above the panel and does not cover its own button; the volume popup too.
- [x] **2.2 Super+L** [Jose]: locks with `swaylock`.
- [x] **2.3 ede-output-power** [Jose]: `--list` shows `Virtual-1 on`; `--off` and `--on` work. Then `ede-idle` with a short `screen_off_after` turns the screen off by itself.
- [x] **2.4 Start on tty1** [Jose]: after a reboot EDE comes up by itself; `~/.local/state/ede/compositor.log` exists with no serious errors.
- [x] **2.5 Log out** [Jose]: "Log out" in the start menu ends EDE and leaves a shell on tty1.
- [x] **2.6 Shut down and restart** [Jose]: work from the menu (logind and polkitd; no polkit agent of our own).
- [x] **2.7 Pointer settings in the log** [Jose]: with EDE running, `ede-compositor-apply` sends `pointer.*`, `touchpad.*` and `cursor.*` with no error in the log.
- [x] **2.8 Workspace notice** [VM] (new on 2026-12-20): on a workspace switch (pager or Ctrl+Alt+Left/Right) the workspace name shows in the middle for 1 s. Checked headless and with the real applier.
- [ ] **2.9 The .deb** [Jose]: on a clean sid VM, `tools/make-deb.sh --deps`, `sudo apt install ./ede_*.deb`, pick "EDE" in the display manager or run `startede-compositor` from a console: the session comes up.
- [ ] **2.10 Real hardware** [Jose] (when there is one): touchpad (tap, natural scrolling, typing pause) and mouse speed.
- [x] **2.11 Super opens the start menu with any focus** [VM] (new on 2026-12-21): with a window focused, press and release Super: the menu opens, arrows and Escape work, and the window gets the keyboard back. Super+L and Super+Tab do not open it.
- [x] **2.12 Hider, double click, time message** [VM] (new on 2026-12-21): the fold button is shaded under the pointer; a double click on a layout in the keyboard dialog applies it; the message of "synchronise" in `ede-timedate` fits the screen, stays above the window and keeps the focus when the window behind is clicked (fixed on 2026-12-21, point 31).

- [x] **2.13 Submenus stay on screen** [VM] (new on 2026-12-24; rebuild ede-compositor and restart the session): start menu, Settings: the whole submenu is visible, moved up as needed. On a screen too short for it, it starts at the top and scrolls when the pointer reaches the lower edge. Passed (Jose, VM, 2026-12-31).
- [x] **2.14 Lock with a menu open** [VM] (new on 2026-12-24; rebuild ede-compositor and restart the session): run `sleep 5; ede-screen-lock` in a terminal and open the start menu before it locks: the menu closes and typing the password unlocks. Passed (Jose, VM, 2026-12-31).
- [x] **2.15 Lock screen in the user's language** [VM] (new on 2026-12-31; rebuild ede-screen-lock, needs `libpam0g-dev`): with a Spanish session, Super+L. Typing shows the layout name translated under the ring; a wrong password shows the translated words for verifying and wrong; Escape shows the one for cleared; Caps Lock shows its translated name (the words are in `session/ede-screen-lock/locale/swaylock/es.po`); the right password unlocks. Passed (Jose, VM, 2026-12-31).

**Branch `claude/test-report-fixes` (Jose, 2026-12-21):** 2.2, 2.3, 2.11, 3.3 and 5.2 to 5.4 pass; 2.12 not run yet.

## 3. Panel and applets

- [x] **3.1 No entry twice** [VM]: every program shows once in the start menu (17 duplicates before; the menu dump shows none now).
- [x] **3.2 Icons in the menu** [Jose] (FLTK 1.4 menus): every item has its icon, submenus close as before.
- [x] **3.3 Every entry launches its program** [Jose].
- [x] **3.4 Hider** [Jose]: folds and gets the mouse again; also at scale 1.5 (test 1.6).
- [ ] **3.5 Super and Escape** [Jose]: still work after another window took the focus.
- [x] **3.6 Taskbar button menu** [Jose]: right click shows Restore, Minimize, Maximize and Close, with an icon on Close.
- [x] **3.7 Taskbar and another workspace** [Jose]: does activating a window of another workspace switch to it?
- [x] **3.8 Volume** [Jose]: slider position at scale 1.5.
- [ ] **3.9 System tray** [Jose]: empty, it takes no room; with a real indicator (`nm-applet --indicator`, not installed) icon, menu and click work.
- [ ] **3.10 Battery** [Jose]: with no battery the applet hides without errors.
- [x] **3.11 Clock 12/24 h** [VM]: change the format in `ede-timedate`; the panel clock follows at once.
- [x] **3.12 Keyboard flag** [Jose]: with no layout chosen it shows the system one (Spanish) and follows a change in `ede-keyboard-conf`.
- [x] **3.13 Panel settings** [Jose] (checked headless on sway): `tools/build.sh ede-core ede-panel ede-panel-conf` and every applet (`ede-removable-media` and `ede-updates` too), log out and in. Right click on an empty part of the panel, "Panel settings...". Tick and untick applets, move them up and down, "Apply": the panel changes at once, open windows stay in the window list and tray icons stay. "Defaults" gives 14 applets. Passed (Jose, VM, 2026-12-31).
- [x] **3.14 Panel position and width** [Jose]: top and bottom, 60 % and 100 %; the start menu, the calendar and the volume popup open towards the screen. Passed (Jose, VM, 2026-12-31).
- [ ] **3.15 Automatic hiding** [Jose] (tried headless only): windows use the whole screen; a strip stays at the edge (4 px of dark blue by default; 2 px were not seen in the VM, 2027-01-01) and its thickness and colour can be changed in the "Position" tab; the pointer at the edge brings the panel back; it stays while a menu or popup is open; Super opens the start menu with the panel shown; Ctrl+Alt+Tab shows it; at scale 1.5.
- [ ] **3.16 Right click** [Jose]: on a window button, its own menu; on a tray icon, what it did before; elsewhere, "Panel settings...".
- [ ] **3.17 Virtual desktops** [Jose] (checked headless on `ede-compositor`): rebuild `ede-core`, `ede-compositor`, `ede-applet-pager`, `ede-panel-conf`, log out and in. In the panel settings choose 1, 2, 3 and 4 desktops and "Apply": the switcher follows, with 1 it is gone and the window list takes its room; windows of a removed desktop appear on the last one; the choice survives logging in again.
- [ ] **3.18 Start menu and drop-down** [Jose] (checked headless on `ede-compositor`): rebuild `ede-core`, `ede-panel`, every applet and `ede-panel-conf`, log out and in. The start menu opens against the left edge. Tick the drop-down in the panel settings: three applets stay beside the clock and the keyboard layout, the others are in the column of the arrow; volume and brightness work from there; it closes by itself.
- [ ] **3.19 Right click on applets** [Jose]: right click on volume, network, Bluetooth, removable devices and updates does the applet's action, not the panel's menu.
- [ ] **3.20 Quick launch on the left** [Jose] (new on 2026-12-24): rebuild `ede-panel-conf`. In "Panel settings", "Left side", "Quick launch" is right below "Start menu" when off; a saved list keeps its order, use "Move up". After Apply the field is at the left, right after the menu button.
- [ ] **3.21 The panel appears at once** [VM] (new on 2026-12-25): rebuild `ede-applet-bluetooth` (and `ede-bluetooth-conf`), log out and in. The panel shows with the desktop, not a second or two later.
- [ ] **3.22 Panel fixes of 2026-12-31** [Jose] (not seen on the real screen yet; pull, `tools/build-all.sh` and build `ede-compositor`, log out and in): with the panel at the top the desktop icons are all below it; with a narrow panel at the top the calendar and the volume popup open below it; with the volume popup open, a right click on the panel shows the settings menu at the pointer; the "Keyboard" and "Keyboard shortcuts" windows open in the middle of the screen; with a narrow or self-hiding panel the start menu does not cover it; in "Panel settings", "Move up" goes past an applet the panel does not show (brightness in a VM).

## 4. Desktop

- [x] **4.1 Desktop and icon menus** [Jose] (FLTK 1.4): an icon on each item, no grey strip at the top left, both menus anchored while a dialog is open.
- [x] **4.2 Icons do not overlap** [Jose]: create several launchers and drop an icon on another; it goes to the nearest free cell.
- [x] **4.3 A created launcher works** [Jose].
- [x] **4.4 Arrange and delete icons** [Jose].
- [x] **4.5 Icon of the "Calculator" launcher** [Jose]: its own, not the generic one.

- [x] **4.6 Home and trash icons** [VM] (new on 2026-12-21): the home icon opens the file manager; drop a test folder on the trash and it shows papers; right click, "Empty trash" asks and empties it; "Delete" on an icon moves it to the trash; the two boxes of the "System icons" tab of the desktop options hide and show them.
- [x] **4.8 Delete key** [VM] (new on 2026-12-21): select one or several icons and press Delete: it asks once and moves them to the trash; "Home" and "Trash" stay.
- [x] **4.9 Icons never overlap** [VM] (new on 2026-12-21): hide "Home", drag another icon to its place and show it again; change the scale to 2 and back to 1.
- [x] **4.7 Home Folder in the start menu** [VM] (new on 2026-12-21): the entry opens the file manager in the home folder.

## 5. Settings tools

- [x] **5.16 Cursor size in "Mouse and touchpad"** [VM] (new on 2026-12-21): the "Cursor" tab has the same list of sizes.
- [x] **5.15 Cursor size list** [VM] (new on 2026-12-21): "Cursor size" in `ede-appearance` is a list (24, 30, 36, 48, 72, 96 with Adwaita); choosing one and "Apply" changes the pointer.

- [x] **5.14 Cursor size over windows** [VM] (new on 2026-12-21): choose a cursor size of 48 in `ede-appearance` and "Apply": the pointer is large over the desktop, the panel and EDE windows, also those already open.

- [x] **5.1 ede-appearance, window frames** [Jose]: title bar colours and height change; open windows are redrawn at once.
- [x] **5.2 ede-appearance, live** [Jose]: colours, style, font and icon theme apply without a restart.
- [x] **5.3 ede-appearance, themes** [VM]: the list opens downwards; it shows the theme in use, or "Personalized"; choosing one fills the dialog and "Apply" saves it; "Defaults" and "Apply" bring back "Default Light".
- [x] **5.4 High contrast** [VM]: choose "High Contrast Dark" and press "Apply": the whole interface grows (also open windows), the title bar is 32 and the cursor 48 over the desktop and the frames.
- [x] **5.5 ede-desktop-conf, font** [Jose]: "Browse" opens a list with every font in its own face and a size spinner (4-96); OK applies and saves; Cancel or closing changes nothing; the font shows in the field and on the icons.
- [x] **5.6 ede-input-conf** [Jose]: natural scrolling and speed apply at once; another cursor theme (Adwaita) and size 48 are used by programs started afterwards.
- [ ] **5.17 ede-input-conf, left-handed** [Jose]: "Left-handed (swap the buttons)" and "Apply": the right button clicks and the left one opens the menus; unticking it brings them back.
- [ ] **5.7 ede-shortcuts-conf** [Jose]: add `Super+T` running `foot`, press it, change it, remove it. Remove a default (Alt+F9): it stops at once and stays removed after a restart.
- [ ] **5.8 ede-keyboard-conf** [Jose]: changing the layout applies at once and the flag follows.
- [ ] **5.9 ede-timedate, calendar** [VM]: the right weekday for today, week starting on Monday, Spanish names, arrow keys across month and year ends, tooltip with the distance in days or months.
- [ ] **5.10 ede-timedate, 12/24 h** [VM]: choosing 12 h and 24 h is saved and used by the clock (test 3.11).
- [ ] **5.11 ede-timedate, time and zone** [Jose]: needs polkit; with no agent it must warn, not hang.
- [ ] **5.12 ede-preferred-applications** [Jose]: choose browser, terminal and file manager; they are used.
- [ ] **5.13 ede-screensaver-conf** [Jose]: save and it applies (lock and screen off after the chosen time).
- [ ] **5.18 ede-mixer** [Jose] (checked headless against a test server with silent devices; needs `pulseaudio-utils`): with music playing, the program appears under Playback and its slider and Mute change what is heard; output slider, port (speakers or headphones) and Default; the microphone under Inputs; a change made with the panel applet shows in the mixer; "Mixer..." in the applet opens it.
- [ ] **5.19 ede-display-conf** [Jose] ("Screens" in Settings; headless only so far, with screens that have no list of resolutions): the list shows the resolutions of the monitor; change one and keep it; change it again and wait 15 seconds, the old one comes back; scale 150 %; after logging in again the kept setting is there. With a second screen in VirtualBox: drag it to each side and unplug it.
- [ ] **5.20 ede-printers** [Jose] (checked headless against a test server with a simulated printer; needs `cups` and `libcups2-dev`; be in the group `lpadmin`): "Printers" in Settings; a real printer appears under "Add a printer", add it and print the test page; options (paper, both sides, colour) and a print from the document viewer use them; pause, send a job, cancel it, resume; switch the printer off and see the notice; remove it. Say if a password is asked for and whether it is accepted.
- [ ] **5.21 ede-users** [Jose] (checked headless; needs `accountsservice`): `tools/build.sh ede-users`, "Users" in Settings. Your account shows "(you)" and, if it is the only administrator, cannot be deleted, locked or made standard. Add a test user (the password window of polkit must appear), log out and in as that user; change its name and password, make it administrator and back, lock and unlock it, delete it with and without its home folder. Cancel the password window once: nothing changes and it says so.
- [ ] **5.22 Settings in the database** [Jose] (new on 2026-12-24): rebuild everything. The old `.conf` files are not imported: set theme, preferred programs, idle and keyboard flag again; each is kept after logging in again. `ede-db` lists the keys and refuses a value of the wrong type or out of range.
- [ ] **5.23 Rounded corners** [Jose] (new on 2026-12-25, only checked headless): rebuild everything (FLTK, `tools/build-all.sh`, and the compositor), log out and in. In "Appearance" there are five boxes: buttons and fields, menus, popup windows, panel bar, and in "Window frames" the corners of the frames. Tick each and "Apply": the start menu and its submenus, the calendar and volume popups, the panel and the frames get round corners (the wallpaper shows in them, no black pieces); calculator, IDE and games follow buttons and fields when started again; untick and all are square. Try another style (gtk+), a scale of 150 %, and resizing a window from a round corner. Partly done (Jose, VM, 2026-12-31): rounded window frames are OK; the other rounding boxes are not reported.

## 6. Applications

- [ ] **6.46 ede-writer** [Jose] (checked headless in sway): install `libcmark-dev gnuplot-nox`, `tools/build.sh ede-writer` (rebuild `epad` and `ede-ide` too). "Writer" in the Office menu; write, the preview follows; Format menu and Ctrl+B, Ctrl+I, Ctrl+1; insert a table, both charts and a picture; the toolbar, with its icons and tooltips (also in `epad`); export to PDF and to HTML and open both; print on a real printer (needs `cups-client`); F9, F5, F3 with the focus in the text; drag the bar; save a new document (`.md` is added), close with changes; Spanish texts. In `epad`, open, save and search still work (the window moved to `ede-editor-core`).
- [ ] **6.47 ede-sheet** [Jose] (checked headless in sway): `tools/build.sh ede-sheet`. "Spreadsheet" in the Office menu; type numbers (also with a decimal comma) and `=SUMA(A1:A5)`; accents with dead keys, starting a cell too; F2, double click, Escape; drag and Shift+arrows, the sum in the status line; copy a formula and paste it elsewhere, paste into and from another program; Ctrl+D; insert and delete rows and columns, undo; resize a column; save, open, close with changes; open a CSV made by another program; scroll with the wheel.
- [ ] **6.1 ede-ide** [VM: opened a file headless]: starts from the menu (Development) and from `foot` with `ede-ide file.c:12`; highlighting, search and replace, go to line, bookmarks, tabs (drag, middle click); F9 compiles a C file, a click on an error jumps to it, F5 runs it in the terminal of the bottom panel; preferences and session are saved; printing to PDF.
- [ ] **6.54 ede-ide toolbar, options and tabs** [headless sway]: rebuild `ede-ide`. Every toolbar button has an icon; drag a document tab to another place (Window menu and saved session keep that order); `ede-ide -f a.c -l 3`, `ede-ide --file=a.c`, `ede-ide -n` (no last session). F5 on a Python program with `input()`: it runs in the bottom panel, takes what is typed, and Stop ends it.
- [ ] **6.13 epad** [headless sway]: "Text Editor" in Accessories and `epad file.txt`; open, save, save as; closing with changes asks; Escape closes only the find bar; find, replace, go to line; drop a file; Spanish texts. In `ede-ide`, check that search and replace and highlighting still work (their code moved to `ede-editor-core`).
- [ ] **6.2 ede-dialog** [Jose]: `ede-dialog --error "text"` shows the notice; launching from the menu something with no executable shows the error dialog (no crash, no `core`).
- [ ] **6.3 ede-help** [Jose] (needs a browser): opens the help in the browser; with none it warns.
- [ ] **6.4 "Debian Reference" entry** [Jose]: with no browser it must show a notice box instead of doing nothing.
- [ ] **6.5 ede-calc** [Jose]: normal sums; 1/0 gives "Error".
- [ ] **6.6 ede-image-view** [Jose]: opens PNG, JPG and SVG.
- [ ] **6.7 ede-image-view, edits** [Jose]: right-click menu: rotate left, right and 180, flip both ways, undo; drag a rectangle and "Crop to selection"; Save of a PNG, and "Save as" of a JPG (becomes a PNG); the `*` in the title and the question when leaving with changes. (Checked headless: rotate, crop and Save; the Ctrl shortcuts and Save as were not.)
- [ ] **6.8 ede-paint** [Jose]: Paint is in the start menu (Graphics). Every tool (pencil, brush, airbrush, eraser, fill, picker, magnifier, line, rectangle, ellipse, rounded rectangle) with both buttons, the three fill styles and the sizes; undo and redo; selection, crop, clear; Image menu (flip, rotate, invert, canvas size); open and save PNG and BMP; look of the tool icons. (Checked headless: the tools, zoom, selection, undo, rotate and Save of a PNG.)
- [ ] **6.50 ede-tip** [Jose]: tips of the day.
- [ ] **6.51 ede-about** [Jose]: opens (content still to be rewritten).
- [ ] **6.9 Run Program (ede-launch)** [Jose]: runs what is typed.
- [ ] **6.10 Centred dialogs** [VM]: `ede-launch --launch browser` with no browser, and Log out in the start menu: both boxes open in the middle of the screen, and the information icon is level with the first lines of the text, not on the top edge.
- [ ] **6.52 ede-notify-daemon** [Jose]: several notifications at once without overlapping; actions.
- [ ] **6.11 ede-bug-tools** [Jose]: `ede-bug-report` opens a GitHub issue; `ede-crasher` shows when a crash is provoked.
- [x] **6.12 ede-files** [Jose]: "File Manager" in Accessories of the start menu; double click on a folder of the desktop (also one with spaces, like "new folder") opens it in ede-files; starts with no errors; copy, move, delete, trash, drag and drop, "open with". None of these operations was ever tested. 2026-12-31: a folder created by another program did not show on the desktop until it restarted (fixed the same day, the folder is watched). Jose, same day: start, open a desktop folder, copy, delete and "open with" pass; drag and drop fails (the compositor ignored every drag). Drag and drop fixed the same day and passed (Jose).
- [ ] **6.14 ede-calendar** [Jose] (checked headless: month, new event, saved): new, edit and delete an event, a repeating one (delete one day or all); double click on a day; arrows and Page Up/Down; import an `.ics` file; everything in Spanish.
- [ ] **6.15 ede-music** [Jose] (checked headless without sound): with songs in the music folder it starts its own mpd and lists them; play, pause, seek, volume; search; save and load a playlist; the music goes on after closing the window.
- [ ] **6.16 ede-player** [Jose] (checked headless without sound): the control window and the video window together; sound; full screen; subtitles; drag a file onto the window; close the video window and open another file.
- [ ] **6.17 ede-mail** [Jose] (checked headless against a local test server, unencrypted): account settings with a real account; password (and keyring if there is one); read, attachments in both directions, reply, forward, delete; a second account and the "From" choice; OAuth with a Google and a Microsoft account (needs a client ID, see `apps/ede-mail/CLAUDE.md`, and a browser).
- [ ] **6.18 ede-web** [Jose] (checked headless on a test machine): needs `libwpewebkit-2.0-dev`; "Web browser" in the menu; real sites (text, pictures, video with sound); typing with accents and the Spanish n with tilde; tabs, back, bookmarks, history, a download; copy and paste with another program; resize the window; preferences (search address); speed of scrolling.
- [ ] **6.19 Removable devices** [Jose] (checked headless against a fake udisks2): needs `udisks2`. Plug a USB stick in: a notice says where it is mounted and an icon appears in the panel; open it, unmount it, eject it (the notice says it is safe, the icon goes); eject while a file is open (it must say it cannot); an SD card or a CD if there is one; an encrypted stick (unlock with a wrong and a right passphrase). In the VM the stick is attached with the USB menu of the host.
- [ ] **6.20 ede-screenshot** [Jose] (checked headless): needs `grim`, `slurp`, `wl-clipboard`, the new compositor and ede-core. "Screenshot" in the menu; whole screen, a window, a region; the delay with a menu open; Print, Shift+Print, Ctrl+Print; Escape while choosing; copy and paste into another program; save.
- [ ] **6.21 Screen brightness** [Jose] (needs a laptop or any machine with a backlight; only a fake brightnessctl so far): install `brightnessctl`, rebuild ede-core; the panel icon (wheel, click, slider), the slider and Cancel in "Screen Lock and Power Saving", and the brightness keys of the keyboard. It never goes fully dark. In the VM: no icon and no slider.

- [ ] **6.22 ede-sysmon** [Jose] (checked headless): needs the new ede-core. "System monitor" in the menu and Ctrl+Shift+Escape; sort by each column, search, "only my processes"; end and force end a program of yours; lower its priority; try on a process of root (it must say there is no permission); the three graphs while something is busy; a USB stick in the disks tab.
- [ ] **6.23 ede-docview** [Jose] (checked headless): needs `libpoppler-glib-dev` to build. "Document Viewer" in the menu, and "Open with" on a PDF from the file manager; real documents (large, scanned, with accents); search, selection and copy, middle-button paste; Ctrl+wheel and the Ctrl shortcuts; drop a file; print to a real printer; a web link opens the browser.
- [x] **6.24 ede-archive** [Jose] (checked headless): needs `libarchive-tools` and `7zip`. "Archive Manager" in Accessories, and "Open with" on an archive from the file manager; open zip, tar.gz, 7z and rar; extract all and a selection, also onto files that exist; create with and without a password; drop files on the window and on the new-archive dialog; Ctrl shortcuts and Backspace. Done by Jose on 2026-12-31 in the VM, all steps (rar and dropping files on the window not tried).
- [ ] **6.25 ede-diskusage** [Jose] (checked headless): "Disk usage" in System. It reads the home folder at start; try Whole disk, Choose folder and Up; enter folders from the list and the rings (click in the middle goes up); "Open folder" from the right button; stop a long reading with Escape; keys: arrows, Enter, Backspace, F5, Ctrl+O, Ctrl+C.
- [ ] **6.26 ede-updates** [Jose] (checked headless in the cloud with PackageKit 1.2.8, not on Debian sid): needs `packagekit`. A notification two minutes after login when there are updates and the panel icon; "Software updates" in the System menu; check now; update a few (password asked by the polkit dialog); search, install and remove a package and read the list of changes before accepting; cancel a download.
- [ ] **6.27 ede-menu-edit** [Jose] (checked headless): rebuild the start menu applet and ede-launch too. "Menu Editor" in Settings; hide a program and see it leave the start menu about 5 seconds later, show it again; rename one and change its icon; move one to another menu; add a new one (also "run in a terminal") and start it from the menu; restore and delete; a terminal program such as htop now opens in a terminal from the menu.
- [ ] **6.28 ede-logs** [Jose] (checked headless in the cloud with a made-up journal, systemd 255, not on Debian sid): "Logs" in the System menu; the messages of this boot appear; change period, level and origin; search a word; "Follow new messages" and plug a USB stick in; "Only this program"; copy a line and save to a file. With a user outside `adm` the status line must say that only your messages are shown.
- [ ] **6.29 ede-find** [Jose] (checked headless): needs `plocate` and `xdg-utils`. "Find files" in Accessories; search by name with and without "Use the index" (a new file only shows without it until `updatedb` runs); `*.txt`; containing text; only folders; last week; sort by each column; open a file and a folder, open the containing folder, copy the path; stop a long search of `/` with Escape.
- [ ] **6.30 ede-applet-clipboard** [Jose] (checked headless): needs `wl-clipboard` and `cliphist`; rebuild `ede-core` and `ede-compositor` and log in again (if `panel.applets` was saved by hand, add `clipboard`). Copy texts and a picture (Ede Screenshot, "copy") from several programs, also Firefox; pick an old one from the panel icon and paste it; close the program the text came from and paste again from the history; "Clear history"; a password copied from a password manager must not show up; with the panel on top the menu opens downwards.
- [ ] **6.31 System information** [Jose]: rebuild (`tools/build.sh ede-sysinfo`), install `pciutils` and `usbutils`, open "System information" from Settings; the four tabs tell the truth about the computer, "Copy all" pastes without name or addresses.
- [ ] **6.32 clock calendar popup** [Jose] (checked headless): rebuild `ede-core`, `ede-applet-clock`, `ede-timedate` and `ede-calendar`, log in again. Click the clock: the month opens above it, today highlighted, week starting on Monday; `<`, `>`, the wheel, a grey day, a click on the month title (back to today); "Calendar" and "Date and time" open their programs; a click outside, a second click on the clock and Escape close it; with the panel on top it opens downwards; after Ctrl+Alt+Tab, Tab to the clock and Enter, then arrows, Home and Escape.
- [ ] **6.33 ede-disks** [Jose] (checked headless on disk images): needs `udisks2`; `tools/build.sh ede-disks`, "Disks and partitions" in the menu. The system disk must not let you change what is in use. With a USB stick you can erase: new partition table, two partitions, format (also with a password, then unlock and lock), grow and shrink an ext4 or NTFS one with files in it and see they are intact, check, eject. "Health" on the computer's own disk. The password window of polkit must appear where needed.
- [ ] **6.34 ede-charmap** [Jose] (checked headless in the cloud on Ubuntu 24.04): needs `unicode-data`, `unicode-cldr-core` and `fonts-noto-color-emoji`; rebuild (`tools/build.sh ede-charmap`). "Character map" in Accessories; search "corazon", "euro" and "U+00F1"; Down to the results, Enter twice, "Copy" and paste in another program; the emoji groups and a skin tone; choose a font; "Recently used" after closing and opening again; Escape empties the search, then closes.
- [x] **6.35 ede-passwords** [Jose] (checked headless): needs `gnome-keyring` and `libsecret-1-dev`; `tools/build.sh ede-passwords ede-session`, then log out and in from the login screen. "Passwords" in the menu shows the keyring "Login" without asking for its password (if it asks, say so). Add one with "Generate", show it, copy it and paste it; it must not appear in the clipboard history; after 45 seconds or closing the window it can no longer be pasted. Edit, delete, lock and unlock the keyring (the system password window must appear). A password saved by another program (ede-mail, a browser) is listed. Do not delete the keyring "Login". Done by Jose in the VM on 2026-12-31 (with a keyring of its own for lock, unlock and delete).
- [ ] **6.36 ede-screenshot, video** [Jose] (checked headless): needs `wf-recorder` and `pipewire-pulse`; rebuild `ede-screenshot` and `ede-core` (new key) and log in again. Record the screen, a window and a region; the window must minimize and not be in the video; stop from the window and with Ctrl+Shift+Print; open the video in the video player; record with "Of the computer" while something plays, and with "Microphone".
- [ ] **6.37 ede-fonts** [Jose] (checked headless in the cloud on Ubuntu 24.04): `tools/build.sh ede-fonts`. "Fonts" in Accessories; search, change style, write in "Text", look at an emoji font, "About font", "Copy name" and paste. "Install..." a `.ttf` of your own: it appears, and other programs see it after opening them again; "Remove" asks and deletes it; on a system font "Remove" is off. Open a `.ttf` from the file manager: it is shown with "Install".
- [ ] **6.38 ede-colorpicker** [Jose] (checked headless in the cloud): rebuild (`tools/build.sh ede-colorpicker ede-screenshot`; `ede-core` has a new header). "Colour Picker" in the Graphics menu; "Pick a colour", click a point and check the colour; the magnifier with clicks and arrows; Escape while choosing cancels; "Copy" and paste in another program; type a HEX and Enter; "Adjust..."; the recent colours after closing and opening again. Also on a scaled screen and on a second screen. Take one screenshot with `ede-screenshot` too (its code moved).
- [x] **6.39 ede-notes** [Jose] (checked headless in the cloud): `tools/build.sh ede-notes` (`ede-core` has a new header). "Notes" in Accessories; write a note with accents, create another, search without accents; close and open again; delete one and restore it from the Note menu; export and import; undo with Ctrl+Z; open one of the files of `~/.local/share/ede/notes` in another editor, change it and go back to Notes; log out while writing and check nothing is lost. Done by Jose in the VM on 2026-12-31 (undo goes back in chunks).
- [ ] **6.40 ede-alarms** [Jose] (checked headless in the cloud): `tools/build.sh ede-alarms ede-applet-clock ede-session`, install `sound-theme-freedesktop`, log out and in. Click the clock, "Alarms and timers". Add an alarm two minutes ahead and a short timer, close the window: both ring with sound; "Snooze" and "Stop" work. A repeating alarm rings on its day. Suspend past an alarm: on waking it rings, or says it was missed if more than ten minutes late. After logging in again the alarms are still there.
- [ ] **6.41 ede-scan** [Jose] (checked headless with SANE's test backend): install `sane-utils` and `sane-airscan`, `tools/build.sh ede-scan`. "Scanner" in the Graphics menu; the scanner is found; scan a page from the glass in A4, colour and grey; if it has a feeder, several sheets; "Cancel" while scanning stops the machine; turn and delete pages; save as PDF, open it and print it at 100 % (same size as the original); save two pages as JPEG; close with a page not saved.
- [ ] **6.42 ede-diff** [Jose] (checked headless in the cloud): `tools/build.sh ede-diff`. "Compare Files" in the Accessories menu; open two versions of a text file with accents; the differences are coloured and F7/F8 go through them; click the strip on the right; "Ignore spaces" and "Ignore case"; select lines, Ctrl+C and paste; "Save patch..."; drop one and two files from the file manager (not tried); `ede-diff a b` from a terminal. Rebuild `ede-core`, `ede-docview` and `ede-archive` too: check that a dropped file still opens in both.
- [ ] **6.43 Weather applet** [Jose] (checked headless in the cloud with a fake `curl`, the real forecast not yet seen): install `curl`, `tools/build.sh ede-core ede-panel ede-applet-weather`, log out and in. Tick "Weather" in the panel settings (it is off by default). Click the icon by the clock, search your town, OK: the temperature shows within seconds. Click it: conditions and four days. Try "Change place" and Fahrenheit. With no network it says so and the panel does not freeze.
- [ ] **6.45 ede-camera** [Jose] (checked headless with a made-up camera): install `ffmpeg`, `tools/build.sh ede-camera` (rebuild `ede-core` and `ede-screenshot` too). "Camera" in the Multimedia menu; the picture of the webcam is smooth and mirrored; take a photo (it is not mirrored), with the self-timer too; record a video with sound and play it (picture and voice together); close while recording; open the camera in another program first; unplug a USB camera and plug it again.
- [ ] **6.44 ede-remote** [Jose] (checked headless with TigerVNC and FreeRDP's own server): install `libvncserver-dev` and `freerdp3-sdl`, `tools/build.sh ede-remote`. "Remote Desktop" in the Network menu; save an RDP and a VNC connection; connect to a Windows computer (or xrdp) and to a VNC server: keyboard with AltGr and accents, pointer, wheel, clipboard both ways, full screen (F8 leaves it in VNC), sound in RDP, a wrong password, a computer that is off.
- [ ] **6.48 Toolbars and icons on the buttons** [Jose]: rebuild `ede-core` first. In every changed program the icons are seen (also with a dark theme), buttons with text are not cut off, toolbar buttons do what the menu does and have a tooltip. `ede-web` checked headless on 2026-12-24.
- [ ] **6.49 ede-files, links and moving** [Jose] (do this first): rebuild `ede-files`. Delete a folder that holds a link to another folder: the other folder keeps its files; delete the link alone. Move a folder with files (Cut, Paste): no questions, nothing lost; also move to a USB stick. 2026-12-31: a right click on empty space closed the program (fixed the same day); retry from the move step. The four steps without a stick (delete with a link inside, delete a link, move a folder, move to another file system) passed in the VM the same day (Jose). Left: the real USB stick.
- [ ] **6.53 Toolbars of the file manager and the image viewer** [Jose]: rebuild `ede-files` and `ede-image-view`. Cut, copy, paste and delete from the file manager toolbar; icons in Properties and "Open with"; in the viewer, crop and save from the toolbar. Delete with `..` selected does nothing.
- [ ] **6.55 ede-terminal** [Jose]: build `ede-terminal` and `ede-launch`; opening a console program from the menu uses it. Type a long command and resize the window slowly: no repeated copies. Ctrl+C copies a selection and interrupts without one, Ctrl+V pastes. Drag tabs. Change font and colours in Edit > Preferences. Try `vim`, `top`, dead keys (accents) and AltGr.
- [ ] **6.56 Default programs** [Jose] (2026-12-31; rebuild `ede-core`, `ede-launch`, `ede-files`, `ede-image-view`, `ede-player`): double click in `ede-files` and on the desktop on a text file, a picture, a PDF, a video, an audio file, a `.zip` and a `.md`: each opens in the EDE program, without the "Choose program" dialog. A web link opens in `ede-web`, a mail address in `ede-mail`.
- [ ] **6.57 Keyring password window** [Jose] (2026-12-31; install `libgcr-4-dev`, build `ede-keyring-prompt` and `ede-session`, log out and in): in Passwords, create a keyring with a test name: EDE's window asks for the password twice, in Spanish, not GNOME's. Lock it, unlock it with a wrong password and then the right one. Escape cancels. Delete the test keyring at the end. Also see that the window gets the keyboard when another program asks.

## 7. Games

- [ ] **7.1 Icons and menu** [VM]: the eight games are under Games, each with its own icon.
- [ ] **7.2 emines** [Jose]: three levels, flags, chord (click on a number or middle button), keyboard (arrows, space, `f`); the first click is never a mine.
- [ ] **7.3 esudoku** [Jose]: easy, medium, hard; pencil marks, hint, check, keypad buttons and keyboard.
- [ ] **7.4 ecasino** [Jose]: the start window offers "Casino", "Solitaire" or "Quit"; solitaire: draw one or three, undo, click to pick up and put down, double click or right button to the foundation.
- [ ] **7.5 echess** [Jose]: legal moves, castling, en passant, promotion menu, check and mate, opening book, undo, hint, flip, 4 levels (no move takes much more than 2 s).
- [ ] **7.6 eck, equbix, emastermind, exbill** [Jose]: playable (win and loss in emastermind, XBill).

## 8. Session

- [ ] **8.1 Autostart** [Jose]: programs of `~/.config/autostart` and `/etc/xdg/autostart` start (OnlyShowIn, NotShowIn, Hidden honoured).
- [ ] **8.2 Resolution change on the fly** [Jose]: desktop and panel adapt.
- [ ] **8.3 Spanish keyboard** [Jose]: in every window and on the lock screen.
- [ ] **8.4 Real D-Bus services** [Jose]: UPower (battery), logind (log out, shut down), timedated (`ede-timedate`).

## 9. Accessibility

- [ ] **9.1 Orca with a GTK program** [Jose]: a first test before any screen-reader work (`sudo apt install orca`); only to learn whether it works on the own compositor (`accessibility.md`, A.1).
- [ ] **9.2 High-contrast themes and cursor size**: see 5.4 (`accessibility.md`, D.1).
- [ ] **9.3 Orca with the EDE programs** [Jose]: after rebuilding FLTK and everything (`sudo apt install cargo orca at-spi2-core`), start Orca and move with Tab and the arrows through `epad`, a settings tool, its menus and a message box: each control is spoken. Then the panel and the desktop, where silent items are expected to be noted (`base/ede-fltk/CLAUDE.md`, Pending).
- [ ] **9.4 Screen reader key** [Jose]: Super+Alt+S starts Orca and speaks; again stops it; after logging out with it on it starts again.
- [ ] **9.5 Keys** [Jose]: in "Accessibility" (Settings) try sticky, slow and bounce keys, and the number pad as a mouse.
- [ ] **9.6 Magnifier** [Jose]: Super+plus, Super+minus and Super+0; the view follows the pointer and stays smooth.
- [ ] **9.7 Keyboard only** [Jose]: Ctrl+Alt+Tab to the panel and the desktop; Tab, arrows, Enter and the Menu key.
- [ ] **9.8 Login screen** [Jose]: Tab through it, the "Accessibility" menu, zoom, and Orca speaking before logging in (needs greetd).

## 10. Graphical login

greetd shows it on VT 7 at boot. Way out if it fails: Ctrl+Alt+F2, log in, `sudo systemctl disable --now greetd`.

- [x] **10.1 Login** [VM, against a fake greetd]: after a reboot the screen appears with the last user; the right password starts EDE in Spanish; a wrong one says so and allows another try.
- [x] **10.2 Log out** [Jose]: "Log out" returns to the login screen.
- [x] **10.3 Buttons** [Jose]: Restart and Shut down. Passed (Jose, VM, 2026-12-31).
- [ ] **10.6 Suspend** [Jose, on real hardware]: the computer sleeps and wakes. On `ede-sid` (VirtualBox, s2idle only) it never woke and the VM had to be reset (2026-12-21); the button stays.
- [x] **10.4 Choices** [Jose]: another session, another keyboard layout, "Other..." user. Passed (Jose, VM, 2026-12-31). The layout chosen at login applies only to typing the password, by design.
- [ ] **10.5 Login screen settings** [VM, window only]: "Login screen" in Settings asks for the password on Save; colour, picture, autologin and switching the graphical login off work after a reboot. Saving with the password passed on 2026-12-21; automatic login too; seeing the colour, the picture and switching it off applied is left.

## 11. Network (applet and connections dialog, 2026-12-23)

Install `network-manager`, rebuild `ede-core` (the panel's default list has the new applet), `ede-network-core`, `ede-network-conf` and `ede-applet-network`, and log in again. If `panel.applets` was saved by hand, add `network` to it.

- [x] **11.1 Wired** [Jose]: the icon and its tooltip; disconnect and connect from the menu. Done by Jose on 2026-12-31 in the VM (second adapter; disconnect and connect in the NetworkManager journal).
- [x] **11.2 Connections** [Jose]: "Network connections..." opens the dialog; set a manual address on the wired connection, then back to automatic (watch for the password dialog of polkit). Done by Jose on 2026-12-31 in the VM (manual address saved, then automatic again).
- [ ] **11.3 Wi-Fi** [Jose, on a machine with a card]: new protected network, wrong password, forget, hidden network.
- [ ] **11.4 VPN** [Jose, if there is one]: import the file, connect and disconnect.

## 12. Bluetooth (applet and devices dialog, 2026-12-23)

Install `bluez` and `libspa-0.2-bluetooth`, rebuild `ede-core` (the panel's default list has the new applet), `ede-bluetooth-core`, `ede-bluetooth-conf` and `ede-applet-bluetooth`, and log in again. If `panel.applets` was saved by hand, add `bluetooth` to it. All of it needs a computer with a Bluetooth adapter (or a USB one passed to the VM).

- [ ] **12.1 Radio** [Jose]: the icon; switch Bluetooth off and on from the menu and from "Bluetooth" in Settings.
- [ ] **12.2 Pairing** [Jose]: a phone (confirm the passkey), a keyboard (type it) and a headset; then a phone starting it, with "Visible to other devices".
- [ ] **12.3 Use** [Jose]: connect and disconnect the headset from the menu, hear sound through it, see its battery; "Forget".

## What Claude can check without Jose

- The CI of `ede` on GitHub after each merge.
- Repeat test 8 of FLTK's `test/wayland_layer_shell` with patch 0005 on the VM (`base/ede-fltk/CLAUDE.md`).
