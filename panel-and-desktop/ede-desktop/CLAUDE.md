# ede-desktop

Desktop: a layer-shell background layer with the wallpaper, the icons of ~/Desktop and a context menu; default links (desktop-links).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules; `toplevel_raise()`)
- ede-data
- ede-fltk

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- A tiled wallpaper is built by `create_tile()` (`Wallpaper.cpp`); the copy being shown (tiled or stretched) is owned by `Wallpaper::scaled`. Before 2026-12-23 the tiling read past the source pixels and leaked the tile.
- Configuration in `edelib::Db` (no `.conf`, migrated 2026-12-16): keys `desktop.*` (`color`, `wallpaper_use`, `wallpaper`, `wallpaper_mode`) and `icons.*` (`label_*`, `one_click_exec`); the default values, with a wallpaper that exists, are in `ede-core/data/defaults.sql` (a wallpaper with no directory is one of those installed in `wallpapers/`). The icon positions go to the user database as `icons.pos.NAME.x` / `.y`. The whole database is read again when the notice from `ede-desktop-conf` arrives. Tested headless on `ede-compositor` (default value and user value); pending: drag an icon and see that it is saved.
- If the compositor closes the layer (its output disappears) it creates it again on another output, retrying every second.
- SIGTERM: the handler only writes to a self-pipe; the shutdown is done in the main loop.
- Dialogs (Create/Edit launcher and icon chooser) are **non-modal**: the desktop keeps answering with them open. Only one launcher dialog at a time: if it is open, asking for it again (Create launcher or Edit) brings it to the front wherever it is, with what was typed, also if minimised, and the icon chooser on top (`edelib::toplevel_raise`, by app_id and title). The desktop and icon menus are anchored to the desktop layer by passing their button to `popup()`; without it FLTK hangs them from the last focused window (an open dialog) and they close by themselves. Only `DesktopIcon`s are selectable (`dynamic_cast`), because the desktop adds its hidden `Fl_Menu_Button` to itself while a menu is open.
- **Icon chooser** (`IconPicker.cpp`, replaces `edelib::icon_chooser`, which decoded the ~19 000 64×64 SVG of Papirus before showing, in a modal loop: it froze the desktop and left the images in the cache). Now only the theme names are listed; each icon is decoded when it becomes visible, from an idle of 15 ms at most, scaled to 48 px, and the large image is dropped. Categories by directory (apps, places, devices, mimetypes…), search while typing, keyboard (arrows, PgUp/PgDn, Home/End, Enter) and double click; Browse with `Fl_File_Chooser` and a callback (no nested loop). It returns the theme name or the file path. It is created the first time and reused.
- Icon options: when the new configuration arrives (`ede-desktop-conf`) the labels of all the icons are measured again, so font, size and width apply at once. "Engage with just one click" (`one_click_exec`): a left click opens the icon (not after dragging it or with Shift); without the option, double click.
- **Rename in the label**, as in Cinnamon: a click on the label of the already selected icon (alone, and without "one click" to open) or F2 puts, in place of the label (not drawn meanwhile), a transparent multi-line field, with its font, width, colours and a dotted border (with background if the labels have it; `draw_rename_field()` redraws what is underneath at every change), the name selected and the exact height, which grows as you type; Enter or a click outside applies it, Escape cancels; a double click on the label opens the icon (the rename waits 0.5 s). The label is drawn outside the icon widget: a click on it counts as a click on the icon (`label_below_mouse()`). It needs the compositor to give the keyboard to the desktop layer when it is clicked (`on_demand`): `ede-compositor` does.
- Opening an icon (Open, double click, one click) runs `ede-launch` with the path quoted by `edelib::shell_quote()`: a launcher starts its program and a folder opens in the preferred file manager (`ede-files` by default). Before 2026-12-20 a name with spaces ("new folder", the default) reached `ede-launch` as two arguments and a folder was run as a program, so it could not be opened.
- Icon menu: Open, Edit (launchers only), Rename... and Delete. Rename: a launcher changes its Name (of the current language) and keeps the file; a folder is renamed on disk (not if the name already exists or contains "/") and keeps its position.
- Create launcher: titles "Create launcher" and "Edit launcher", like the menu entries; default icon `application-x-executable` (the freedesktop standard, a gear with Papirus) and, if it is missing, `empty` of the EDE theme (a blank document, which looked like "no icon"); if there is none, the button says "Choose icon..." and it is saved anyway. Fixed size with `size_range(w, h, w, h)` and Enter in a field confirms (OK is an `Fl_Return_Button`).
- **Files (2026-12-31):** besides folders and launchers, every other file of `~/Desktop` has an icon (of its type, `edelib::MimeType`), and opens with `ede-files --open FILE`, as a double click in the file manager. Hidden names (`.`) have no icon. Tried headless on `ede-sid`: a text file and an image get an icon, a hidden file and a broken link none, and a double click on the text file opens `epad`.
- **The folder is watched (2026-12-31):** with inotify, what appears in or leaves `~/Desktop` from outside gets or loses its icon (before, only at the next start of the desktop). The changes are applied 0.3 s after the last one and wait while a menu, a dialog, the launcher dialog, a drag or a rename holds an icon. A launcher that changes its content is not read again.
- **Not under the panel (2026-12-31):** `ede-panel` writes what it covers to `$XDG_RUNTIME_DIR/ede-panel-area` ("top bottom", in pixels; 0 when it hides by itself) and calls the foreign callback `ede-desktop-area`; icons are shown outside it. What is saved is where each icon was put (`wanted_x`/`wanted_y`), so it goes back when the panel leaves.
- **Icons that do not overlap (8.1.7):** an icon takes its box and the label under it; `Desktop::place_free()` keeps the requested place if it is free and otherwise takes the nearest free cell of the grid (that of `arrange_icons()`). It applies to a new icon with no saved position and when dropping dragged icons. A saved position is respected as it is on loading. Tested headless on `ede-compositor` (8 new icons without overlapping; an icon dropped on another goes to the nearest free cell).

## Pending

- Create launcher: touch-ups Jose asks for (icon button that does not look clickable, "Use startup notification" useless on Wayland, choosing an installed program as in Cinnamon). The "..." buttons of Execute and Working directory still use `fl_file_chooser`/`fl_dir_chooser` (nested modal loop: the desktop redraws but gets no clicks while they are open).
- Maximise: solved by the own compositor (8.1.4), which respects `size_range(w, h, w, h)` (doc 06, point 2).
- With a modal edelib dialog open (`ask`, `input`, `alert`: nested loop), SIGTERM does not close the desktop until the dialog is closed (the self-pipe is only served in the main loop).
- Optional: move the chooser to edelib (replace `IconChooser`) if another component needs it.
- Wallpaper on multi-monitor and HiDPI.

## How to test

- Headless on `ede-compositor` (grim for screenshots; input with vinput, persistent virtual mouse and keyboard).

## Tests in the VM

- ✅ (8.1.7) Icons that do not overlap: create several new launchers and drop an icon on another; it goes to the nearest free cell.
- ✅ Wallpaper (image and colour), icons (double click, drag), context menu.
- ✅ Create launcher: title, default gear, and asking for it again with the dialog open brings it to the front in its place, with what was typed and with focus (VM 2026-12-15).
- ✅ That the created launcher works.
- ✅ Icon chooser (doc 06, point 4; VM 2026-12-15, with ASan/UBSan too): it opens in under half a second; search, categories, "All icons", keyboard, double click and Browse; the desktop menu and an icon's menu work with the dialog and the chooser open; with the dialog open, Create launcher or Edit bring it to the front where it is, with what was typed (also minimised).
- ✅ Create folder with Enter (doc 06, point 5; VM 2026-12-15; fix in ede-core, `input()` with OK `Fl_Return_Button`).
- ✅ Rename in the label (click on the label of the selected icon, F2; transparent field) and with Rename... (launcher and folder), one click, font, size and label width, no leftovers when deselecting (doc 06, points 8–10 and 17; VM 2026-12-15).
- ✅ Arrange icons, delete icons.
- ✅ Icon of the "Calculator" launcher: its icon and not the generic one.

- ✅ (2026-12-19, branch `claude/menu-fltk14-migration`) Menus on FLTK 1.4: desktop and icon menus with an icon on each item, no grey strip at the top left, and both menus anchored while a dialog is open.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Home and trash icons (2026-12-21)

- Settings `icons.show_home` and `icons.show_trash` (default 1), set in the "System icons" tab of `ede-desktop-conf`. They are not files of `~/Desktop`: no rename, edit or delete.
- `Trash.cpp` is the home trash of the freedesktop.org Trash specification; files of other file systems are not handled. "Delete" (menu or key, for all the selected icons) and dropping icons on the trash move them there. No restore yet.
- A full trash shows `user-trash-full` with two sheets drawn behind it (Papirus has no papers). Other programs' changes are seen within 2 s.
- Headless checked (ede-sid): drop on the trash, empty it, hide both icons, open the home folder. Real screen: pending.
- Arrow keys do nothing in the context menus of the desktop (seen headless, not looked into).
- `layout_icons()` (start and screen size changes): each icon goes to its saved place, inside the screen, or to the nearest free one. It does not save, so the places return with the old size.

## Keyboard and screen readers (2026-12-23)

- Once the desktop has the keyboard (click, or Ctrl+Alt+Tab): arrows, Home and End move between icons (Shift adds), Enter opens, Ctrl+A selects all, Escape clears, Menu or Shift+F10 opens the menu of the icon or of the desktop. The selected icon has the FLTK focus, so a screen reader says it.
