# base

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

What the rest of EDE is built on. Build these first; the order for everything is in [`tools/repos.txt`](../tools/repos.txt).

| Component | What it is |
|---|---|
| [`ede-core`](ede-core/) | edelib, the common library of EDE Desktop 3.0 (core and GUI), as shared libraries (libedelib, libedelib_gui, SONAME 3), and the CMake pac |
| [`ede-fltk`](ede-fltk/) | FLTK 1.4.3, Wayland only, with the EDE patches |
| [`ede-data`](ede-data/) | Common data: icon themes edeneu and edeneu-svg, wallpapers, MIME types and ede-settings.conf (default appearance) |
| [`ede-office-core`](ede-office-core/) | CSV, spreadsheet formulas and Markdown to HTML for the office tools (libedesheet, libedemark); no windows |
| [`ede-editor-core`](ede-editor-core/) | The base of the text editors: document, editor widget, find and replace, highlighting (libede_editor, static) |
| [`ede-term-core`](ede-term-core/) | The terminal widget: emulation, scrollback, colours (libede_term, static) |
| [`ede-network-core`](ede-network-core/) | NetworkManager over D-Bus for the network applet and the connections dialog (libede_nmclient, static) |
| [`ede-menu-core`](ede-menu-core/) | The reader of the XDG menu for the start menu and the menu editor (libede_menu, static) |
| [`ede-bluetooth-core`](ede-bluetooth-core/) | BlueZ over D-Bus for the Bluetooth applet and the devices dialog (libede_bluez, static) |

`ede-fltk` carries EDE's patches on FLTK 1.4.3 (see its `CLAUDE.md` for the list). `ede-core` provides the CMake rules (`ede_program`, `ede_manual`) that most components use.
