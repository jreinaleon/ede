# Reference VMs: the original EDE 1.2 and EDE 2.1

Goal (Jose, 2026-12-11): have the original EDE running to see how its utilities and configuration dialogs worked, and to decide what to reuse or rewrite for EDE 3.0. They are **X11** reference environments; they are not part of EDE 3.0 (which is Wayland only). Translated to English on 2026-12-17.

Legend: ✅ done · 🔶 partly · ⬜ pending.

## Environment
- **VM `debian-ede`** (VirtualBox): Debian 13 netinst without a desktop, with "SSH server" and "standard utilities"; 2 CPU, 2 GB, 20 GB, VMSVGA without 3D. SSH: `ssh -p 2223 jose@127.0.0.1` (NAT forwarding 127.0.0.1:2223 → 22).
- The VirtualBox console does not allow pasting: everything is done over SSH and scripts are copied with `scp -P 2223`.
- X11: `sudo apt install -y xorg xinit xterm` and `~/.xinitrc` with `exec ~/ede-legacy/ede1/bin/startede`. **`startx` only from the VM console** (`Xorg.wrap` refuses users who are not on the console: "Only console users are allowed to run the X server").
- Prefixes: `~/ede-legacy/ede1` and `~/ede-legacy/ede21`; sources in `~/ede-legacy/src`.

## EDE 1.2 (2007) ✅
Script: **`tools/legacy/build-ede1.sh [--deps]`** (`PREFIX` and `WORK` configurable). It downloads only `ede-1.x/tags/ede-1.2` and `efltk/tags/efltk-2.0.8` from the mirror `github.com/edeproject/svn`, builds eFLTK and EDE with Debian 13's GCC and installs with RPATH (no `LD_LIBRARY_PATH`).

Tested in the cloud with GCC 13 and 14 (Xvfb, screenshots) and in the VM on 2026-12-14 (Jose: it works): edewm, eworkpanel, eiconman (blue background and Terminal icon), etip and the configuration dialogs.

Fixes the script makes (all needed with a current compiler and system):
1. **Build**: permissive C++98, without the optimisations that break old code (`-fno-strict-aliasing -fno-delete-null-pointer-checks -flifetime-dse=0 -fwrapv`); freetype2 and library paths (Xft, fontconfig) that the 2007 `configure` does not find; `efluid` needs an X screen even to convert `.fl` files, so it is built inside `xvfb-run`.
2. **libpng ≥ 1.5** (`Fl_Png.cpp`): direct accesses to `png_struct`/`png_info` replaced by the `png_get_*` functions, `png_jmpbuf` and `png_longjmp`.
3. **64 bits, `Fl_Int_List`**: it stores each integer in a pointer slot (8 bytes), but `Fl_Group::store_sizes()` (used by `Fl_Group` and `Fl_Tile`) and `Fl_Text_Display` read it as `int*`. Windows with `resizable()` came out **empty** (control panel, colours, date…). Fix: `store_sizes()` packs the values in a real `int` array and `Fl_Text_Display` indexes the list element by element.
4. **64 bits, X properties of format 32**: Xlib passes them as `long` arrays, and efltk (`Fl_WM.cpp`) and edewm (`Desktop.cpp`, `Netwm.cpp`) used `CARD32`. edewm published a corrupt `_NET_WORKAREA` and eiconman left the desktop with height 0 (**no background or icons**). The size check of `_NET_WM_STRUT` also compared elements with bytes and never accepted the panel's reservation.
5. **RPATH** also in efltk's tools (`efluid`, `ecalc`, `etranslate`).
6. **`etip/locale/de.po`**: header `charset=CHARSET` (template not filled in); `msgfmt` rejects it when the `.po` is newer than the included `.mo`.

Normal warnings: obsolete `AC_TRY_LINK`… when running `autoconf`; "Cannot find default scheme"; "xbattbar: Can't read proc info" (no `/proc/apm`).

### Programs of EDE 1.2
`edewm` (window manager), `eworkpanel` (panel), `eiconman` (desktop), `econtrol` (control panel), `ecolorconf` (colours and fonts), `edisplayconf` (screen), `ekeyconf` (shortcuts), `emenueditor` (menu editor), `efinder` (file search), `einstaller` (package installer), `esvrconf` (screensaver), `ewmconf` (window manager), `eiconsconf` (desktop icons), `epanelconf` (panel), `etimedate` (date and time), `evolume` (mixer), `elauncher`, `erun`, `etip`.

Also: `exset` (X settings), and inside `eworkpanel` the "About" (`aboutdialog`) and log-out (`logoutdialog`) dialogs, the keyboard chooser (`keyboardchooser`), the battery, CPU and the tray (`dock`). eFLTK 2.0.8 adds `efluid`, `ecalc` and `etranslate`. Checked on 2026-12-15 in `edeproject/svn` (tags `ede-1.0.2`, `ede-1.1`, `ede-1.2` and `trunk`): the three versions have the same programs (1.0.2 without `ekeyconf`).

**Beware of external lists of "components of EDE 1.x"** (for example the one Jose provided on 2026-12-15): they include programs that **do not exist** in any 1.x version. `eshutdown`, `eabout`, `eask`, `enotepad`, `epdfreader`/`epostscript`, `esccplus`, `epostoffice`, `eaddressbook`, `ecalendar`/`eworkbook`, `emplayer` and the package `ede-games` (`emines`, `etetris`…) are not in the code. `ecdplayer` and `Casino` are only menu entries (`datas/programs-links`) that launch external programs, and of `ehelpbook` only an icon exists. `edialog` and `eimage` belong to the `ede-fltk2` branch (EDE 2.0 era), and `efiler` was always a separate project. It is not true either that 1.1/1.2 removed utilities: the list is the same since 1.0.2. For EDE 1.x the reference is the list above.

### What can be reused
- **The code is not ported as is**: eFLTK derives from FLTK 2 (another class hierarchy, `layout()`, `Fl_String`, `Fl_Config`, `Fl_Main_Window` with view/menu/status), not from FLTK 1.4. The integration (edewm, `Fl_WM`, EWMH properties) is also X11.
- **It serves as a model of interface and functions** to rewrite with FLTK 1.4 and edelib. Utilities that EDE 2.1 no longer had and that fit the catalogue (`02-application-catalog.md`): `emenueditor` → 19 (menu editor), `efinder` → 22 (file search), `edisplayconf` → 8 (displays), `evolume` → 7 (mixer), `einstaller` → 20 (software); and `ekeyconf`, `esvrconf`, `ewmconf`, `eiconsconf`, `epanelconf` as references for the dialogs of `ede-conf`. The games are the exception: they are ported (catalogue no. 48, repository `ede-games`).

## EDE 2.1 (2009–2014) ✅
A separate VM (Jose's decision: do not mix): **`debian-ede21`**, like the EDE 1 one, with SSH through `ssh -p 2224 jose@127.0.0.1` (NAT forwarding 127.0.0.1:2224 → 22). If `ssh` says "kex_exchange_identification: Connection reset", the forwarding rule is wrong (guest port other than 22).

Script: **`tools/legacy/build-ede21.sh [--deps]`**. It builds the `master` branches of `ede-core` (edelib 2.1) and `ede`: the original 2.1 plus the fixes for GCC 13/C++23 and those of blocks 1 and 2 (tests, overflows, injection in `ede-timedate`, `write`/`dup`/`chdir`, and 2.7/2.8 of pekwm). None changes the interface. For the exact 2.1 one would build from `3576746` (`ede-core`) and `255d1d8` (`ede`); Jose preferred `master`. It uses Jam (no `-j`), Debian 13's FLTK 1.3 and pekwm; it installs in `~/ede-legacy/ede21`.

Fixes of the script:
1. The `configure` scripts of edelib and EDE only accept FLTK 1.3.0–1.3.9 (pattern `"1.3."[0123456789]`); Debian 13 ships **1.3.11**. The pattern is patched before running them.
2. The HTML manual needs Python 2 asciidoc and fails; everything else is built and `jam -q install` fails anyway if a program is missing.
3. The installer copies icons to `~/Desktop`: it is installed with a temporary `HOME`.

Session: `sudo apt install -y xorg xinit xterm dbus-x11` and `~/.xinitrc` with `exec dbus-launch --exit-with-session ~/ede-legacy/ede21/bin/startede` (evoke needs a session bus); `startx` from the console. Tested in the VM on 2026-12-14 (Jose: it loads fine).

## Pending
- ⬜ Review the configuration dialogs and utilities of EDE 1.2 and EDE 2.1 in the two VMs (screenshots and notes) and write down in the catalogue what is taken from each one.
