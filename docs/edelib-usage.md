# edelib usage: who calls what is left

Question from Jose (2026-12-19): of the functions that stay after the proposals of `edelib-audit.md`, who uses them? This document answers it **per function and per component**.

## Method and limits

- Functions: public declarations of `base/ede-core/edelib/*.h` (one entry per class and name, overloads merged; constructors, destructors and operators are not counted). Classes already proposed for removal in `edelib-audit.md` parts 2 and 4 (menus, `FontCache`, `IconChooser`, dates, `Regex`, `TempFile`, `Directory`, `FileTest`, `File`, `StrUtil`, `Functional`, `Missing`, `Color`) are left out; the `Edbus*` classes are included and marked, because their fate is still undecided (pending 9).
- Users: a component uses a function when one of its `.c`, `.cpp`, `.cc`, `.h` or `.hpp` files (comments removed) contains the whole word and also the class name. `original/` is not counted. Components are the folders listed by `tools/components.sh`.
- Other columns: **internal** = other files of edelib itself; **own class** = only the files whose name starts with the class (a helper, or an inline accessor); **examples/tests** = `base/ede-core/{examples,test,tools}`.
- It matches names, not types, so **used is an upper bound** (common names such as `size` or `get` can match another class) and **nobody** is reliable. Methods inherited from another edelib class (`DesktopFile` from `Config`) are counted for the class that declares them. Nothing was compiled or run.

## Totals

| Set | Functions | Used by EDE | Only inside edelib | Own class only | Examples/tests only | Nobody |
|---|---|---|---|---|---|---|
| Without `Edbus*` | 208 | 129 | 17 | 41 | 15 | 6 |
| With `Edbus*` | 329 | 208 | 35 | 48 | 29 | 9 |

Without `Edbus*`, number of EDE components that call each function: 0: 79, 1: 51, 2: 30, 3: 14, 4: 9, 5: 5, 6 or more: 20.

## Components by number of edelib functions they use

| Component | Functions | Classes |
|---|---|---|
| ede-applet-system-tray | 68 | Debug, EdbusConnection, EdbusData, EdbusDict, EdbusList, EdbusMessage, EdbusObjectPath, IconLoader, edelib-global |
| ede-notify-daemon | 52 | Debug, EdbusConnection, EdbusData, EdbusDict, EdbusList, EdbusMessage, IconLoader, edelib-global |
| ede-files | 49 | DirWatch, ExpandableGroup, IconLoader, IconTheme, MessageBox, MimeType, Resource, Run, Util, Window, edelib-global |
| ede-desktop | 47 | Debug, DesktopFile, ForeignCallback, IconLoader, IconTheme, MessageBox, Resource, Run, SingleInstance, Util, Window, edelib-global |
| ede-applet-battery-monitor | 35 | EdbusConnection, EdbusData, EdbusList, EdbusMessage, EdbusObjectPath, IconLoader, edelib-global |
| ede-applet-start-menu | 33 | Debug, DesktopFile, DirWatch, IconLoader, Run, Util, Xml, edelib-global |
| ede-timedate | 30 | Config, EdbusConnection, EdbusData, EdbusError, EdbusMessage, IconTheme, MessageBox, Window |
| ede-launch | 23 | Debug, DesktopFile, MessageBox, Resource, Run, Util, Window, WindowUtils, edelib-global |
| ede-autostart | 22 | Debug, DesktopFile, IconLoader, MessageBox, Run, Util, Window, WindowUtils, edelib-global |
| ede-shutdown | 21 | CompositorSession, EdbusConnection, EdbusData, EdbusError, EdbusMessage, MessageBox, Run, Window, edelib-global |
| ede-appearance | 18 | CompositorSession, ForeignCallback, IconTheme, MessageBox, Resource, Util, Window, WindowUtils, Xml |
| ede-keyboard-conf | 18 | CompositorSession, Debug, ForeignCallback, LabwcSession, MessageBox, Resource, SingleInstance, Window, WindowUtils |
| ede-panel | 18 | Db, Debug, Resource, Window, edelib-global |
| ede-desktop-conf | 17 | Db, Debug, FontChooser, ForeignCallback, Resource, SingleInstance, Window, WindowUtils |
| ede-tip | 17 | DesktopFile, MessageBox, Resource, Util, WindowUtils, edelib-global |
| ede-conf | 16 | Debug, ExpandableGroup, IconLoader, MessageBox, Resource, Run, Window, edelib-global |
| ede-shortcuts-conf | 15 | CompositorSession, Db, MessageBox, SingleInstance, Window, WindowUtils |
| ede-input-conf | 10 | CompositorSession, MessageBox, SingleInstance, Window, WindowUtils |
| ede-applet-taskbar | 10 | Debug, DesktopFile, IconLoader, edelib-global |
| ede-dialog | 10 | MessageBox, Window |
| ede-bug-tools | 9 | Debug, MessageBox, Run, Window, WindowUtils, edelib-global |
| ede-preferred-applications | 9 | Debug, Resource, Window, WindowUtils, edelib-global |
| ede-applet-keyboard-layout | 8 | ForeignCallback, LabwcSession, Resource, Run, edelib-global |
| ede-screensaver-conf | 8 | MessageBox, Resource, Run, WindowUtils |
| ede-applet-volume | 5 | IconLoader, Run, edelib-global |
| ede-compositor | 3 | MessageBox, edelib-global |
| ede-applet-pager | 2 | Debug |
| ede-games | 2 | MessageBox, edelib-global |
| ede-applet-clock | 1 | Run |
| ede-applet-quick-launch | 1 | Run |
| ede-about | 1 | WindowUtils |
| ede-screen-lock | 1 | edelib-global |

## By class

### CompositorSession: 8 functions

Used by EDE 6, inside edelib 0, own class 0, examples/tests 2, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `compositor_session` | ede-shutdown (1), ede-appearance (1), ede-input-conf (1), ede-keyboard-conf (1), ede-shortcuts-conf (1) | internal (1), own class, examples/tests (1) |
| `compositor_setting_set` | ede-appearance (1), ede-input-conf (1), ede-keyboard-conf (1) | own class |
| `compositor_setting` | ede-appearance (1), ede-input-conf (1) | internal (1), own class |
| `compositor_binding_remove` | ede-shortcuts-conf (1) | own class, examples/tests (1) |
| `compositor_binding_set` | ede-shortcuts-conf (1) | own class, examples/tests (1) |
| `compositor_command` | ede-shutdown (1) | own class, examples/tests (1) |
| `compositor_socket_path` | - | own class, examples/tests (1) |
| `system_keyboard` | - | own class, examples/tests (2) |

### Config: 15 functions

Used by EDE 7, inside edelib 5, own class 0, examples/tests 3, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `clear` | ede-timedate (1) | internal (3), own class, examples/tests (2) |
| `error` | ede-timedate (1) | own class |
| `get` | ede-timedate (1) | internal (3), own class, examples/tests (1) |
| `line` | ede-timedate (1) | own class |
| `load` | ede-timedate (1) | internal (3), own class, examples/tests (2) |
| `save` | ede-timedate (1) | internal (2), own class, examples/tests (2) |
| `set` | ede-timedate (1) | internal (2), own class, examples/tests (2) |
| `config_getline` | - | own class, examples/tests (1) |
| `exist` | - | own class, examples/tests (1) |
| `get_allocated` | - | internal (2), own class, examples/tests (1) |
| `get_localized` | - | internal (3), own class, examples/tests (1) |
| `key_exist` | - | internal (1), own class, examples/tests (1) |
| `num_sections` | - | own class, examples/tests (1) |
| `set_localized` | - | internal (2), own class, examples/tests (1) |
| `strerror` | - | internal (1), own class |

### Db: 16 functions

Used by EDE 8, inside edelib 5, own class 0, examples/tests 3, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `open_default` | ede-panel (1), ede-desktop-conf (1), ede-shortcuts-conf (1) |  |
| `error` | ede-panel (1), ede-desktop-conf (1) | own class, examples/tests (3) |
| `get` | ede-panel (1), ede-desktop-conf (1) | internal (1), own class, examples/tests (1) |
| `get_long` | ede-panel (1), ede-desktop-conf (1) | own class, examples/tests (1) |
| `list` | ede-panel (1), ede-shortcuts-conf (1) | own class, examples/tests (3) |
| `set` | ede-panel (1), ede-desktop-conf (1) | internal (1), own class, examples/tests (3) |
| `bindings` | ede-shortcuts-conf (1) | own class, examples/tests (3) |
| `close` | ede-shortcuts-conf (1) | internal (1), own class, examples/tests (3) |
| `bind` | - | internal (1), own class, examples/tests (3) |
| `exec_script` | - | own class, examples/tests (2) |
| `is_open` | - | own class, examples/tests (1) |
| `open` | - | internal (1), own class, examples/tests (4) |
| `package_path` | - | internal (1), own class, examples/tests (1) |
| `unbind` | - | internal (1), own class, examples/tests (1) |
| `unset` | - | own class, examples/tests (1) |
| `user_path` | - | internal (1), own class, examples/tests (2) |

### Debug: 6 functions

Used by EDE 2, inside edelib 1, own class 3, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `E_WARNING` | ede-applet-start-menu (2), ede-applet-taskbar (2), ede-panel (2), ede-bug-tools (2), ede-applet-pager (1), ede-desktop (1), ede-autostart (1), ede-launch (1), ede-notify-daemon (1), ede-conf (1), ede-desktop-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1) | internal (13), own class |
| `E_DEBUG` | ede-applet-start-menu (2), ede-desktop (2), ede-notify-daemon (2), ede-applet-pager (1), ede-applet-system-tray (1), ede-applet-taskbar (1), ede-panel (1), ede-autostart (1), ede-launch (1) | internal (3), own class |
| `E_FATAL` | - | own class |
| `edelib_error_message_handler_install` | - | internal (1), own class |
| `edelib_log` | - | own class |
| `edelib_logv` | - | own class |

### DesktopFile: 35 functions

Used by EDE 24, inside edelib 0, own class 7, examples/tests 4, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `load` | ede-applet-start-menu (2), ede-desktop (2), ede-tip (1), ede-applet-taskbar (1), ede-autostart (1), ede-launch (1) | own class, examples/tests (1) |
| `path` | ede-desktop (3), ede-applet-start-menu (2), ede-tip (1), ede-applet-taskbar (1), ede-autostart (1), ede-launch (1) | own class |
| `name` | ede-desktop (3), ede-applet-start-menu (2), ede-applet-taskbar (1), ede-autostart (1), ede-launch (1) | own class, examples/tests (1) |
| `exec` | ede-applet-start-menu (1), ede-desktop (1), ede-autostart (1), ede-launch (1) | own class, examples/tests (1) |
| `icon` | ede-desktop (3), ede-applet-start-menu (2), ede-applet-taskbar (1), ede-launch (1) | own class, examples/tests (1) |
| `comment` | ede-desktop (2), ede-applet-start-menu (1), ede-autostart (1) | own class, examples/tests (1) |
| `hidden` | ede-tip (1), ede-applet-start-menu (1), ede-autostart (1) | own class, examples/tests (1) |
| `save` | ede-desktop (2), ede-tip (1), ede-launch (1) | own class, examples/tests (1) |
| `type` | ede-applet-start-menu (2), ede-desktop (1), ede-launch (1) | own class, examples/tests (1) |
| `create_new` | ede-tip (1), ede-desktop (1) | own class |
| `not_show_in` | ede-applet-start-menu (1), ede-autostart (1) | own class, examples/tests (1) |
| `only_show_in` | ede-applet-start-menu (1), ede-autostart (1) | own class, examples/tests (1) |
| `set_exec` | ede-tip (1), ede-desktop (1) | own class |
| `set_name` | ede-desktop (2), ede-tip (1) | own class |
| `terminal` | ede-desktop (1), ede-launch (1) | own class, examples/tests (1) |
| `generic_name` | ede-applet-start-menu (1) | own class |
| `no_display` | ede-applet-start-menu (2) | own class |
| `set_comment` | ede-desktop (1) | own class |
| `set_hidden` | ede-tip (1) | own class |
| `set_icon` | ede-desktop (1) | own class |
| `set_path` | ede-desktop (2) | own class |
| `set_startup_notify` | ede-desktop (1) | own class |
| `set_terminal` | ede-desktop (1) | own class |
| `startup_notify` | ede-desktop (1) | own class |
| `mime_type` | - | own class |
| `set_generic_name` | - | own class |
| `set_mime_type` | - | own class |
| `set_no_display` | - | own class |
| `set_not_show_in` | - | own class, examples/tests (1) |
| `set_only_show_in` | - | own class, examples/tests (1) |
| `set_try_exec` | - | own class |
| `set_type` | - | own class |
| `set_url` | - | own class |
| `try_exec` | - | own class, examples/tests (1) |
| `url` | - | own class, examples/tests (1) |

### DirWatch: 13 functions

Used by EDE 6, inside edelib 0, own class 5, examples/tests 0, nobody 2.

| Function | Used by (files) | Other |
|---|---|---|
| `add` | ede-files (1), ede-applet-start-menu (1) | own class, examples/tests (1) |
| `callback` | ede-files (1), ede-applet-start-menu (1) | own class, examples/tests (1) |
| `init` | ede-files (1), ede-applet-start-menu (1) | own class, examples/tests (1) |
| `shutdown` | ede-files (1), ede-applet-start-menu (1) | own class, examples/tests (1) |
| `notifier` | ede-files (1) | own class, examples/tests (1) |
| `remove` | ede-files (1) | own class, examples/tests (1) |
| `add_callback` | - | own class |
| `add_entry` | - | own class |
| `get_notifier` | - | own class |
| `have_entry` | - | **nobody** |
| `instance` | - | own class |
| `remove_entry` | - | own class |
| `run_callback` | - | **nobody** |

### EdbusConnection (undecided: pending 9): 17 functions

Used by EDE 14, inside edelib 0, own class 2, examples/tests 1, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `connect` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `send_with_reply_and_block` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `error` | ede-notify-daemon (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `send` | ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1) | own class, examples/tests (1) |
| `setup_listener_with_fltk` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | own class |
| `add_signal_match` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | own class, examples/tests (1) |
| `method_callback` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `register_object` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `request_name` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `signal_callback` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | own class, examples/tests (1) |
| `connected` | ede-applet-battery-monitor (1) | own class |
| `disconnect` | ede-notify-daemon (1) | own class, examples/tests (1) |
| `unique_name` | ede-applet-system-tray (1) | own class, examples/tests (1) |
| `wait` | ede-notify-daemon (1) | own class, examples/tests (1) |
| `add_method_match` | - | own class |
| `setup_listener` | - | own class, examples/tests (1) |
| `unregister_object` | - | own class |

### EdbusContainer (undecided: pending 9): 2 functions

Used by EDE 0, inside edelib 0, own class 0, examples/tests 0, nobody 2.

| Function | Used by (files) | Other |
|---|---|---|
| `dispose` | - | **nobody** |
| `unhook` | - | **nobody** |

### EdbusData (undecided: pending 9): 52 functions

Used by EDE 36, inside edelib 11, own class 0, examples/tests 5, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `from_string` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-timedate (1) | internal (1), examples/tests (2) |
| `is_string` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1) | own class, examples/tests (2) |
| `to_string` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1) | internal (1), own class, examples/tests (2) |
| `from_bool` | ede-applet-system-tray (1), ede-shutdown (1), ede-timedate (1) | internal (1), examples/tests (2) |
| `is_array` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `is_variant` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_array` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `to_variant` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `from_uint32` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), examples/tests (2) |
| `is_byte` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `is_dict` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `is_int32` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `is_object_path` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | own class, examples/tests (1) |
| `is_uint32` | ede-applet-battery-monitor (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `to_byte` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_dict` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_int32` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_object_path` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `to_uint32` | ede-applet-battery-monitor (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `type` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (3), own class |
| `from_array` | ede-applet-system-tray (1) | internal (1), examples/tests (2) |
| `from_dict` | ede-applet-system-tray (1) | internal (1), examples/tests (2) |
| `from_int32` | ede-applet-system-tray (1) | internal (1), examples/tests (2) |
| `from_int64` | ede-timedate (1) | internal (1), examples/tests (2) |
| `from_invalid` | ede-applet-system-tray (1) | internal (1), examples/tests (1) |
| `from_variant` | ede-applet-system-tray (1) | internal (1), examples/tests (2) |
| `is_bool` | ede-applet-system-tray (1) | own class, examples/tests (1) |
| `is_double` | ede-applet-battery-monitor (1) | own class, examples/tests (1) |
| `is_int16` | ede-notify-daemon (1) | own class, examples/tests (1) |
| `is_int64` | ede-notify-daemon (1) | own class, examples/tests (1) |
| `is_struct` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `to_bool` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `to_double` | ede-applet-battery-monitor (1) | internal (1), own class, examples/tests (1) |
| `to_int16` | ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_int64` | ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `to_struct` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `basic_type` | - | internal (3) |
| `from_byte` | - | internal (1), examples/tests (2) |
| `from_char` | - | examples/tests (1) |
| `from_double` | - | internal (1), examples/tests (2) |
| `from_int16` | - | internal (1), examples/tests (2) |
| `from_object_path` | - | internal (1), examples/tests (2) |
| `from_struct` | - | internal (1), examples/tests (2) |
| `from_uint16` | - | internal (1), examples/tests (2) |
| `from_uint64` | - | internal (1), examples/tests (2) |
| `is_char` | - | examples/tests (1) |
| `is_uint16` | - | own class, examples/tests (1) |
| `is_uint64` | - | own class, examples/tests (1) |
| `is_valid` | - | internal (1), examples/tests (1) |
| `to_char` | - | examples/tests (1) |
| `to_uint16` | - | internal (1), own class, examples/tests (1) |
| `to_uint64` | - | internal (1), own class, examples/tests (1) |

### EdbusDict (undecided: pending 9): 10 functions

Used by EDE 6, inside edelib 1, own class 0, examples/tests 3, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `begin` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `size` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `append` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (2) |
| `clear` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `end` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (2) |
| `find` | ede-notify-daemon (1) | own class |
| `key_type` | - | own class, examples/tests (1) |
| `remove` | - | own class, examples/tests (1) |
| `value_type` | - | internal (1), own class, examples/tests (1) |
| `value_type_is_container` | - | own class, examples/tests (1) |

### EdbusError (undecided: pending 9): 4 functions

Used by EDE 2, inside edelib 1, own class 0, examples/tests 0, nobody 1.

| Function | Used by (files) | Other |
|---|---|---|
| `message` | ede-shutdown (1), ede-timedate (1) | internal (1), own class |
| `name` | ede-timedate (1) | internal (1), own class |
| `type` | - | internal (1), own class |
| `valid` | - | **nobody** |

### EdbusList (undecided: pending 9): 13 functions

Used by EDE 6, inside edelib 3, own class 0, examples/tests 4, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `begin` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `size` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (2) |
| `create_array` | ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), examples/tests (2) |
| `end` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | internal (1), own class, examples/tests (2) |
| `append` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (2) |
| `clear` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (1) |
| `create_struct` | - | internal (1), examples/tests (2) |
| `list_is_array` | - | internal (1), examples/tests (1) |
| `list_is_struct` | - | examples/tests (1) |
| `remove` | - | own class, examples/tests (1) |
| `remove_all` | - | own class, examples/tests (1) |
| `value_type` | - | internal (1), own class, examples/tests (1) |
| `value_type_is_container` | - | own class, examples/tests (1) |

### EdbusMessage (undecided: pending 9): 18 functions

Used by EDE 12, inside edelib 1, own class 4, examples/tests 1, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `begin` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `size` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `create_method_call` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-shutdown (1), ede-timedate (1) | own class, examples/tests (1) |
| `create_signal` | ede-applet-system-tray (1), ede-notify-daemon (1), ede-shutdown (1) | own class, examples/tests (1) |
| `end` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-timedate (1) | own class, examples/tests (1) |
| `member` | ede-applet-battery-monitor (1), ede-applet-system-tray (1), ede-notify-daemon (1) | internal (1), own class, examples/tests (1) |
| `create_error_reply` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `create_reply` | ede-applet-system-tray (1), ede-notify-daemon (1) | own class, examples/tests (1) |
| `interface` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | internal (1), own class |
| `path` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | internal (1), own class |
| `append` | ede-applet-system-tray (1) | own class, examples/tests (1) |
| `sender` | ede-applet-system-tray (1) | own class |
| `clear_all` | - | own class |
| `destination` | - | internal (1), own class |
| `is_error_reply` | - | own class |
| `is_method_call` | - | own class |
| `is_signal` | - | own class |
| `signature` | - | own class, examples/tests (1) |

### EdbusObjectPath (undecided: pending 9): 5 functions

Used by EDE 3, inside edelib 1, own class 1, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `path` | ede-applet-battery-monitor (1), ede-applet-system-tray (1) | internal (3), own class, examples/tests (1) |
| `append` | ede-applet-system-tray (1) | internal (1), own class, examples/tests (2) |
| `clear` | ede-applet-system-tray (1) | internal (2), own class, examples/tests (1) |
| `valid_element` | - | own class |
| `valid_path` | - | internal (1), own class |

### ExpandableGroup: 8 functions

Used by EDE 8, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `add` | ede-files (2), ede-conf (1) | internal (1), own class |
| `draw` | ede-files (2), ede-conf (1) | own class |
| `handle` | ede-files (2), ede-conf (1) | internal (1), own class |
| `children` | ede-files (2) | internal (1), own class |
| `clear` | ede-files (1) | internal (1), own class |
| `get_scroll` | ede-files (1) | own class |
| `resize` | ede-files (1) | own class |
| `scrolly` | ede-files (1) | own class |

### FontChooser: 1 functions

Used by EDE 1, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `font_chooser` | ede-desktop-conf (1) | own class, examples/tests (1) |

### ForeignCallback: 3 functions

Used by EDE 3, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `foreign_callback_call` | ede-appearance (1), ede-desktop-conf (1), ede-keyboard-conf (1) | own class |
| `foreign_callback_add` | ede-applet-keyboard-layout (1), ede-desktop (1) | internal (1), own class |
| `foreign_callback_remove` | ede-applet-keyboard-layout (1) | internal (1), own class |

### IconLoader: 20 functions

Used by EDE 9, inside edelib 2, own class 8, examples/tests 0, nobody 1.

| Function | Used by (files) | Other |
|---|---|---|
| `get` | ede-files (5), ede-desktop (3), ede-applet-start-menu (1), ede-applet-system-tray (1), ede-applet-taskbar (1), ede-applet-volume (1), ede-autostart (1), ede-conf (1) | internal (2), own class, examples/tests (2) |
| `inited` | ede-files (2), ede-desktop (2), ede-applet-battery-monitor (1), ede-applet-start-menu (1), ede-applet-system-tray (1), ede-applet-taskbar (1), ede-applet-volume (1), ede-notify-daemon (1) | internal (3), own class |
| `set` | ede-desktop (3), ede-files (1), ede-applet-battery-monitor (1), ede-applet-volume (1), ede-notify-daemon (1), ede-conf (1) | own class |
| `get_path` | ede-files (5), ede-desktop (3), ede-applet-start-menu (1), ede-applet-taskbar (1) | internal (1), own class |
| `set_icon` | ede-files (2), ede-notify-daemon (2), ede-applet-battery-monitor (1), ede-desktop (1) | internal (1), own class |
| `get_icon` | ede-files (1), ede-applet-start-menu (1) | own class |
| `init` | ede-files (1), ede-notify-daemon (1) | internal (2), own class |
| `shutdown` | ede-applet-start-menu (1), ede-notify-daemon (1) | internal (1), own class |
| `theme` | ede-desktop (1) | internal (2), own class |
| `current_theme` | - | own class |
| `get_builtin_xpm_icon` | - | own class |
| `get_fallback_icon` | - | own class |
| `get_icon_path` | - | internal (1), own class |
| `instance` | - | own class |
| `load_theme` | - | own class |
| `reload` | - | internal (1), own class |
| `reload_icons` | - | own class |
| `repoll` | - | **nobody** |
| `repoll_icons` | - | own class |
| `set_fallback_icon` | - | own class |

### IconTheme: 10 functions

Used by EDE 6, inside edelib 0, own class 4, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `load` | ede-files (1), ede-desktop (1), ede-timedate (1) | internal (2), own class, examples/tests (2) |
| `clear` | ede-files (2), ede-timedate (1) | internal (2), own class |
| `default_theme_name` | ede-appearance (1) | internal (1) |
| `description` | ede-files (3) | own class |
| `find_icon` | ede-files (1) | internal (1), own class, examples/tests (2) |
| `query_icons` | ede-desktop (1) | internal (1), own class |
| `ede_theme_name` | - | own class |
| `example_icon` | - | own class |
| `stylized_theme_name` | - | own class |
| `theme_name` | - | own class |

### LabwcSession: 6 functions

Used by EDE 4, inside edelib 0, own class 1, examples/tests 1, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `session_keyboard_layout` | ede-applet-keyboard-layout (1), ede-keyboard-conf (1) | own class, examples/tests (1) |
| `labwc_environment_path` | ede-keyboard-conf (1) | own class, examples/tests (1) |
| `labwc_environment_set` | ede-keyboard-conf (1) | own class, examples/tests (1) |
| `labwc_reconfigure` | ede-keyboard-conf (1) | own class |
| `labwc_environment_get` | - | own class, examples/tests (1) |
| `wayland_session` | - | own class |

### MessageBox: 21 functions

Used by EDE 13, inside edelib 1, own class 7, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `alert` | ede-desktop (3), ede-files (2), ede-bug-tools (2), ede-shutdown (2), ede-tip (1), ede-autostart (1), ede-launch (1), ede-conf (1), ede-appearance (1), ede-input-conf (1), ede-keyboard-conf (1), ede-screensaver-conf (1), ede-shortcuts-conf (1), ede-timedate (1) | own class |
| `run` | ede-files (2), ede-bug-tools (2), ede-dialog (1), ede-tip (1), ede-autostart (1), ede-launch (1), ede-conf (1), ede-appearance (1), ede-input-conf (1), ede-keyboard-conf (1), ede-screensaver-conf (1), ede-shortcuts-conf (1), ede-timedate (1) | own class |
| `input` | ede-compositor (5), ede-desktop (2), ede-dialog (1), ede-tip (1), ede-games (1), ede-input-conf (1) | own class |
| `clear` | ede-files (1), ede-desktop (1), ede-autostart (1), ede-shortcuts-conf (1), ede-timedate (1) | own class |
| `message` | ede-dialog (1), ede-bug-tools (1), ede-shutdown (1), ede-timedate (1) | internal (3), own class, examples/tests (1) |
| `add_button` | ede-files (2), ede-dialog (1), ede-timedate (1) | own class |
| `ask` | ede-desktop (2), ede-autostart (1), ede-shutdown (1) | own class, examples/tests (2) |
| `set_text` | ede-files (2), ede-dialog (1), ede-timedate (1) | own class |
| `set_theme_icon` | ede-files (2), ede-timedate (1) | own class |
| `get_input` | ede-dialog (1) | own class |
| `password` | ede-dialog (1) | own class |
| `set_icon` | ede-desktop (1) | own class |
| `set_icon_from_type` | ede-dialog (1) | own class |
| `clear_dialog_icons` | - | own class |
| `clear_themed_icons` | - | own class |
| `focus_button` | - | own class |
| `run_plain` | - | own class |
| `set_input` | - | own class |
| `set_themed_icons` | - | internal (1), own class |
| `set_xpm_icon` | - | own class |
| `themed_dialog_icons` | - | own class |

### MimeType: 5 functions

Used by EDE 4, inside edelib 0, own class 1, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `comment` | ede-files (2) | internal (1), own class, examples/tests (2) |
| `icon_name` | ede-files (2) | own class, examples/tests (1) |
| `set` | ede-files (2) | internal (1), own class, examples/tests (2) |
| `type` | ede-files (2) | internal (1), own class, examples/tests (2) |
| `subclass_of` | - | own class |

### Nls: 3 functions

Used by EDE 0, inside edelib 3, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `nls_locale_from_c` | - | internal (1), own class |
| `nls_locale_to_c` | - | internal (1), own class |
| `nls_support_init` | - | internal (1), own class |

### Resource: 11 functions

Used by EDE 8, inside edelib 0, own class 2, examples/tests 1, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `get` | ede-files (1), ede-applet-keyboard-layout (1), ede-desktop (1), ede-panel (1), ede-launch (1), ede-conf (1), ede-desktop-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-screensaver-conf (1) | own class, examples/tests (1) |
| `load` | ede-files (1), ede-tip (1), ede-applet-keyboard-layout (1), ede-desktop (1), ede-panel (1), ede-launch (1), ede-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-screensaver-conf (1) | own class, examples/tests (1) |
| `save` | ede-files (1), ede-tip (1), ede-desktop (1), ede-panel (1), ede-launch (1), ede-appearance (1), ede-desktop-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-screensaver-conf (1) | own class, examples/tests (1) |
| `set` | ede-files (1), ede-desktop (1), ede-panel (1), ede-launch (1), ede-conf (1), ede-appearance (1), ede-desktop-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-screensaver-conf (1) | own class, examples/tests (1) |
| `find_data` | ede-tip (1), ede-applet-keyboard-layout (1), ede-desktop (1), ede-panel (1), ede-desktop-conf (1) | own class, examples/tests (1) |
| `clear` | ede-files (1), ede-desktop (1), ede-panel (1) | own class, examples/tests (1) |
| `find_config` | ede-appearance (1) | internal (1), own class, examples/tests (1) |
| `get_localized` | ede-conf (1) | own class |
| `find_in_config_dir` | - | own class |
| `get_allocated` | - | own class, examples/tests (1) |
| `set_localized` | - | own class |

### Run: 3 functions

Used by EDE 2, inside edelib 0, own class 1, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `run_async` | ede-files (2), ede-desktop (2), ede-bug-tools (2), ede-applet-clock (1), ede-applet-keyboard-layout (1), ede-applet-quick-launch (1), ede-applet-start-menu (1), ede-applet-volume (1), ede-autostart (1), ede-launch (1), ede-conf (1), ede-screensaver-conf (1) | own class, examples/tests (1) |
| `run_sync` | ede-files (1), ede-launch (1), ede-shutdown (1) | own class, examples/tests (1) |
| `run_async_with_pid` | - | own class |

### SingleInstance: 3 functions

Used by EDE 3, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `single_instance` | ede-desktop-conf (1), ede-input-conf (1), ede-keyboard-conf (1), ede-shortcuts-conf (1) | own class |
| `single_instance_callback` | ede-desktop-conf (1) | own class |
| `toplevel_raise` | ede-desktop (2) | own class |

### Util: 6 functions

Used by EDE 5, inside edelib 0, own class 0, examples/tests 1, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `user_config_dir` | ede-files (1), ede-tip (1), ede-autostart (1), ede-appearance (1) | internal (2), own class, examples/tests (1) |
| `system_data_dirs` | ede-applet-start-menu (1), ede-launch (1), ede-appearance (1) | internal (2), own class, examples/tests (1) |
| `build_filename` | ede-applet-start-menu (2), ede-desktop (2) | own class, examples/tests (1) |
| `system_config_dirs` | ede-applet-start-menu (1), ede-autostart (1) | internal (1), own class, examples/tests (1) |
| `user_data_dir` | ede-applet-start-menu (1), ede-appearance (1) | internal (2), own class, examples/tests (1) |
| `user_cache_dir` | - | own class, examples/tests (1) |

### Window: 8 functions

Used by EDE 3, inside edelib 0, own class 2, examples/tests 0, nobody 3.

| Function | Used by (files) | Other |
|---|---|---|
| `show` | ede-files (3), ede-bug-tools (2), ede-dialog (1), ede-desktop (1), ede-panel (1), ede-autostart (1), ede-launch (1), ede-shutdown (1), ede-conf (1), ede-appearance (1), ede-desktop-conf (1), ede-input-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-shortcuts-conf (1), ede-timedate (1) | own class, examples/tests (3) |
| `hide` | ede-files (3), ede-bug-tools (2), ede-dialog (1), ede-panel (1), ede-autostart (1), ede-launch (1), ede-shutdown (1), ede-conf (1), ede-appearance (1), ede-desktop-conf (1), ede-input-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-shortcuts-conf (1), ede-timedate (1) | own class, examples/tests (1) |
| `resize` | ede-files (1), ede-desktop (1), ede-panel (1), ede-shortcuts-conf (1) |  |
| `component` | - | own class |
| `double_buffer` | - | **nobody** |
| `flush` | - | **nobody** |
| `reload_settings` | - | own class |
| `single_buffer` | - | **nobody** |

### WindowUtils: 1 functions

Used by EDE 1, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `window_center_on_screen` | ede-about (1), ede-tip (1), ede-autostart (1), ede-bug-tools (1), ede-launch (1), ede-appearance (1), ede-desktop-conf (1), ede-input-conf (1), ede-keyboard-conf (1), ede-preferred-applications (1), ede-screensaver-conf (1), ede-shortcuts-conf (1) | own class |

### Xml: 2 functions

Used by EDE 2, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `xml_load_file` | ede-applet-start-menu (1), ede-appearance (1) | internal (2), own class, examples/tests (1) |
| `xml_save_file` | ede-appearance (1) | own class, examples/tests (1) |

### edelib-global: 4 functions

Used by EDE 4, inside edelib 0, own class 0, examples/tests 0, nobody 0.

| Function | Used by (files) | Other |
|---|---|---|
| `global` | ede-desktop (4), ede-applet-start-menu (3), ede-applet-system-tray (2), ede-panel (2), ede-tip (1), ede-compositor (1), ede-applet-battery-monitor (1), ede-applet-keyboard-layout (1), ede-autostart (1), ede-bug-tools (1), ede-launch (1), ede-screen-lock (1), ede-conf (1), ede-preferred-applications (1) | internal (6), examples/tests (12) |
| `inited` | ede-files (2), ede-desktop (2), ede-applet-battery-monitor (1), ede-applet-start-menu (1), ede-applet-system-tray (1), ede-applet-taskbar (1), ede-applet-volume (1), ede-notify-daemon (1) | internal (4) |
| `init` | ede-files (3), ede-games (2), ede-compositor (1), ede-applet-start-menu (1), ede-notify-daemon (1) | internal (5), examples/tests (1) |
| `shutdown` | ede-applet-start-menu (2), ede-shutdown (2), ede-files (1), ede-notify-daemon (1) | internal (5), examples/tests (1) |
