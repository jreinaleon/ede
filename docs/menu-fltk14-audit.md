# Audit: FLTK-derived menu and window code in ede-core

Status (2026-12-19): done on branch `claude/menu-fltk14-migration`, not merged.
The 11 edelib menu files and `examples/menu.*` are removed; `ede-desktop`,
`ede-applet-taskbar` and `ede-applet-start-menu` use FLTK 1.4 menus, built with no
warnings. `WindowUtils.cpp` is kept. The real-screen test is still pending.
The table below is the audit made before the migration.

Date: 2026-12-19. Branch: `claude/menu-fltk14-audit`.
FLTK headers checked: `/home/claude/prefix/include/FL` (FLTK 1.4.3 with the
Wayland patches).

## Files

| File | Copyright header | Used outside ede-core | FLTK 1.4 replacement | Delete after test? |
|---|---|---|---|---|
| `src/MenuBase.cpp`, `edelib/MenuBase.h` | Bill Spitzak, 1998-2005 | `StartMenu.cpp` | `Fl_Menu_` (add, copy, find_item, picked, value, mode, shortcut, text, textfont and related members exist) | Yes, after the menu tests pass |
| `src/Menu_add.cpp` | Bill Spitzak, 1998-2005 | none directly | `Fl_Menu_::add()` family | Yes, with `MenuBase.cpp` |
| `src/Menu_global.cpp` | Bill Spitzak, 1998-2005 | none directly | No direct equivalent found. `MenuBase::global()` installs a global shortcut handler. Keep, or move to a small ede-core helper | No, needs a decision |
| `src/MenuItem.cpp`, `edelib/MenuItem.h` | Bill Spitzak, 1998-2006 | `DesktopIcon.cpp`, `Desktop.cpp`, `TaskButton.cpp`, `StartMenu.cpp`, `XdgMenuReader.cpp` | `Fl_Menu_Item` (label, callback, user_data, shortcut, flags, labelcolor, labelfont, labelsize, labeltype exist) | Yes, after the desktop and start-menu tests. The edelib `image()` member and `init_extensions()` need checking against `Fl_Menu_Item` |
| `src/MenuBar.cpp`, `edelib/MenuBar.h` | Bill Spitzak, 1998-2005 | `examples/menu.cpp` only | `Fl_Menu_Bar` | Yes, after the example runs |
| `src/MenuButton.cpp`, `edelib/MenuButton.h` | Bill Spitzak, 1998-2006 | `DesktopIcon.cpp`, `Desktop.cpp` (popup) | `Fl_Menu_Button` (popup exists) | Yes, after the desktop context menu test |
| `src/MenuTooltip.cpp` | edelib authors (2012), Bill Spitzak 1998-2011 | none found | `Fl_Tooltip` | Yes, after confirming it has no caller |
| `src/WindowUtils.cpp`, `edelib/WindowUtils.h` | edelib authors (2009-2011), Bill Spitzak 1998-2006 | 13 call sites of `window_center_on_screen()` | No centring method in `Fl_Window`. Use `Fl::screen_work_area()` and `position()`, which is what the function already does | Replace the function body, keep the name |

## Notes

- The menu classes are used only through `Fl_Menu_`-style members
  (`value()`, `callback()`, `label()`, `size()`, `user_data()`, `menu()`,
  `popup()`, `copy()`, `add()`), which FLTK 1.4 also has.
- `.text(` and `->tooltip(` appear in the callers. They are not confirmed
  as members of `Fl_Menu_Item` in FLTK 1.4 and need checking before the
  switch.
- `MenuTooltip` shows no caller in the repository. It is a candidate for
  removal once the build confirms that.
- `Menu_global.cpp` is the only file with no clear FLTK 1.4 replacement.
  Its removal needs a design decision (see the open question below).

## Open questions

1. Global menu shortcuts (`Menu_global.cpp`): keep them in ede-core, or
   move them to the desktop?
2. Replacing the edelib menu classes changes how menus draw and behave.
   Every replacement needs a test on screen before the old file is deleted.

## Next steps

1. Check `image()`, `labeltype`, `text()` and `tooltip()` against FLTK 1.4.
2. Switch `window_center_on_screen()` to `Fl::screen_work_area()`, build,
   and test one settings tool.
3. Replace the menu classes one at a time (`Fl_Menu_Button` in the desktop
   first), testing each before deleting its file.
