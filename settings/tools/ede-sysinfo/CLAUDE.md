# ede-sysinfo

System information: what the computer and its system are (catalogue no. 27). New (2026-12-23).
It only reads; it changes nothing.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `lspci` (pciutils) and `lsusb` (usbutils); without them the window says which is
  missing and shows the rest.

## Build

`tools/build.sh ede-sysinfo` from the root of `ede`; tests with `--tests`.

## Specification

- `core/info.{h,cpp}`: reads and parses `/etc/os-release`, `/proc`, `/sys` and the output of
  `lspci -vmmk -nn` and `lsusb` (no shell, C locale, killed after 4 s). No window; tested by
  `tests/test_info.cpp`.
- Tabs: Overview (system, computer, processor, memory, graphics), Storage (physical disks and
  mounted filesystems of devices; network filesystems are not asked), Devices (PCI and USB),
  Network (interfaces, MAC and IP addresses).
- "Copy all" copies the four tabs as text, without the computer name, MAC or IP addresses.
  Ctrl+C copies the chosen line. F5 or "Refresh" reads again.
- In the control centre and Settings (`X-EDE-Settings`). One instance. No settings.

## Pending

- No sensors, screens or battery. Device names are those of lspci and lsusb (English).
- No manual in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- ⬜ Test 6.31 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
