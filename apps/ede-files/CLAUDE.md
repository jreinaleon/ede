# ede-files

File manager of EDE Desktop 3.0 (catalogue no. 2, `ede/docs/02-application-catalog.md`). Ported to FLTK 1.4, CMake and Wayland on 2026-12-19 (see State). The code is the original EDE 1.x/2.x `efiler` (Vedran Ljubovic, 2006–2008; last commit in 2016); this repository was called `efiler` until 2026-12-18.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## State

- **Ported (2026-12-19).** `CMakeLists.txt` builds `ede-files` with `ede_program()` from ede-core. The original Makefile and Jamfile are removed.
- **Name (2026-12-20):** the program is `ede-files`, like the repository and every other EDE program (`ede-<thing>`); the rule "app_id = program name and a `.desktop` with that name" (`docs/rules/code.md`) needed one name for the three. It was `efiler` until then. The settings are `ede/ede-files` (nothing was saved under the old name on a real system).
- **Opening a file (2026-12-31):** the user's mailcap first, then the default program of the type (`edelib/MimeApps.h`, run through `ede-launch`), else the "Choose program" dialog.
- **Desktop entry (2026-12-20):** `ede-files.desktop` (Accessories through `Utility`, `FileManager`, `MimeType=inode/directory`, icon `system-file-manager`), installed to `${EDE_APPLICATIONS_DIR}`. `ede-launch` opens folders with the preferred file manager (default `ede-files`) and the desktop opens folder icons through `ede-launch`. `Exec` has no field code: the start menu does not expand `%f`/`%F` (they would arrive as a literal path).
- X11 removed: the `X11/xpm.h` and `FL/x.H` includes and the window-icon call (`edelib::Window::window_icon`, gone from ede-core). The icon on Wayland comes from the desktop entry (to check when the program has one).
- `edelib/String.h` and `edelib/List.h` (retired) replaced by `std::string` and `std::list`. Deprecated calls replaced: `edelib::file_exists`/`file_readable`/`file_writeable`/`dir_exists`/`dir_writeable` by `access()` and `std::filesystem` (edelib has no `file_test()` any more); FLTK 1.4 `Fl_Tile::position` by `move_intersection`, `Fl_Input::position` by `insert_position`.
- Bugs fixed while porting: a use of a stream after `fclose()` in the copy error path; a `printf` with a directory name as its format; an unsigned loop index in the location bar that never ended; and a `Fl::check()` inside the directory-watch callback that re-entered the same callback until the stack overflowed (found with ASan).
- Debug prints (`retval`) removed.
- `--version` answers through `EDE_APPLICATION` (prints `ede-files x.y.z`). File > New starts `ede-files` with the folder quoted (`edelib::shell_quote`), so names with spaces work.
- **Checked:** builds with FLTK 1.4.3 and the ede-fltk patches (cloud session, Ubuntu 24.04, ede-core installed to a prefix); starts and runs for 8 to 12 seconds on headless Weston with ASan and UBSan without reports; `tools/check/no-x11.sh` OK.
- **Warnings: none** (clean build with GCC 13 and the default flags; the GCC of Debian sid also found two unused counters in `Flu_Wrap_Group::layout`, removed on 2026-12-20). The legacy C string code (`strcpy`/`strcat`/`snprintf` with fixed buffers) was made bounded: `snprintf` with `sizeof`, `memcpy` with a checked length, `std::string` for the directory paths, and the dead `get_sys_dir()` and `DOC_PATH` removed. Fixed on the same pass: the `start` pointer in the whitespace trimmer (set by the loop before), the size formatting overflow above 10 GB, a NULL mailcap printed with `%s`, and the uid/gid types in Properties.
- **Not tested:** copying, moving, deleting, the trash (the freedesktop Trash protocol is still an idea), drag and drop, the mailcap "open with" flow, and the real screen.
- **Standard library (2026-12-23):** memory, file handles and strings are owned by standard types (`std::string`, `std::vector`, `std::map`, `edelib/Handle.h`); `ScanDir.h` wraps `scandir()`. `Fl_Icon_Browser.cxx` (a copy of FLTK's browser) and `Flu_Wrap_Group.cpp` are left as they are. Fixed on the way: every copied file got one extra byte (0xFF) at the end; "Overwrite all" skipped the rest of the files; folders could not be renamed, and a removed folder stayed in the list; the file manager could overflow with long names, mount points or large user ids.
- **Tried (2026-12-23):** headless sway, Ubuntu 24.04: listing, sorting, properties, copy and paste of a file (identical), rename, delete, icon view and folder tree. Not tried: move, drag and drop, the progress window with many files.
- **Known and not changed:** mailcap files are only read when none exists (a misplaced brace in `mailcap.cpp`), so "open with" never follows the system mailcap; deleting a folder that contains a symbolic link to a folder deletes the contents of the link's target.

- **Links, move and data loss (2026-12-23):** what copy, move and delete work on is listed by `fsops.cpp` (no FLTK; test `tests/test_fsops.cpp`). Deleting and moving never follow a symbolic link: the link itself is removed or moved. Before, deleting a folder that held a link to a folder deleted what was in the target. A move on the same filesystem renames a folder in one piece (before, it asked to overwrite each file it had just moved, and "Overwrite" deleted it). The same filesystem is told by the device of the files, not by the mount table. A move to another filesystem removes a source only if it was copied. Copying still follows links (a link to a folder above it is not detected).

- **Drag and drop (2026-12-31):** the drop never pasted on Wayland (both views returned 0 and asked the primary selection, as on X11); now `FL_DND_RELEASE` returns 1 and FLTK sends the paste. Dragging a file that is not selected drags that one.
- **Drag icon (2026-12-31):** while files are dragged, the icon and name of the one under the pointer follow it (with `(+N)` for several), through `fl_wl_dnd_icon()` (ede-fltk patch 0013). Tried headless on `ede-sid` in the list and icon views.
- **`--open FILE` (2026-12-31):** opens one file as a double click does (the mailcap program, the warning for an executable, or "Open with"), with no file manager window; `ede-desktop` uses it for its file icons.
- **Right click on empty space (2026-12-31):** it crashed (no focused file, a null path), for instance to paste into an empty folder; now the menu there offers only Paste. Properties from the menu bar with nothing focused no longer crashes either. Tried headless on `ede-compositor` (Debian sid).
- **Toolbar and button icons (2026-12-24):** `edelib/ToolBar.h` below the menu (parent folder, home, refresh; cut, copy, paste, delete; icon view, detailed list, directory tree, hidden files); icons on the buttons of Properties, "Open with" and the progress window. Fixed with it: Delete with `..` selected or focused deleted the contents of the parent folder (after asking); `..` is now never deleted, cut or copied. Headless sway, Ubuntu 24.04: parent folder, tree, hidden files and icon view from the toolbar, Delete on `..` does nothing, Spanish tooltips. Not tried: the dialogs' icons, cut, copy, paste and delete from the toolbar.

## Tests in the VM

- ✅ Headless on `ede-sid` (2026-12-20): `ede-launch "<desktop>/new folder"` opens that folder in `ede-files` (screenshot); `--launch file_manager` alone and a preference that is not installed also start it; the start menu dump lists `ede-files.desktop` under Accessories; Papirus has `system-file-manager`.
- ⬜ Real screen: "File Manager" in Accessories with its icon; double click on a new folder of the desktop opens it.

## "Open with" and mailcap (2026-12-25)

- The programs are read from `~/.config/ede/mailcap`, else `~/.mailcap`; the system files are not read (shell syntax and `test=` are not supported). Until 2026-12-25 a file that existed was never read, so a choice was forgotten at the next start.
- The path goes to the program as one word (`mailcap_command()`); `test_mailcap` and `test_fsops` cover this and the copy of a folder that holds a link back to it (kept as a link).

## Depends on

- ede-core (`find_package(ede-core)`, `ede_program()`)
- ede-fltk (FLTK 1.4 with the Wayland patches)

## Pending

- The ideas of the original `TODO` file (drag and drop in the tree, notifications from edelib, the freedesktop Trash protocol).
- Licence: no `COPYING` yet (decision of Jose, see `docs/STATUS.md`); the files carry the original copyright notices.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Start menu (2026-12-21)

- `ede-home.desktop` puts "Home Folder" at the top level of the start menu (`X-EDE-Toplevel`).
- Deleting in ede-files does not use the trash yet (`ede-desktop` does).
