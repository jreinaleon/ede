# ede-sysmon

The system monitor of EDE: the processes (end them, change their priority) and how busy the
processor, the memory, the network and the disks are (catalogue no. 11). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: nothing else; everything is read from `/proc` and `/sys/block` (Linux 5.3 or
  later, for `pidfd`).

## Build

`tools/build.sh ede-sysmon` from the root of `ede`; tests with `--tests`.

## Specification

- `core/proc.{h,cpp}` reads `/proc`; `core/control.{h,cpp}` acts on a process. No window in
  either; tested by `tests/test_sysmon.cpp` (parsers, and signals and priority on a child).
- A process is named by its pid **and** its start time, and signals go through a `pidfd`, so a
  reused pid is never touched. Process 1 is refused.
- Processes tab: name, pid, user, processor (percent of the whole machine, all processors
  together), resident memory, nice value and state; sort by clicking a column; search by name,
  command line or pid; "Only my processes" (on at start). End (SIGTERM) and Force end
  (SIGKILL) ask first. Priority sets the nice value of every thread (-10, -5, 0, 10, 19);
  raising it needs privileges, and the program only says so (no privileged helper).
- Keyboard: arrows, pages, Home and End in the list, Delete, Shift+Delete, the Menu key or
  Shift+F10.
- Resources tab: history of the processor (with one bar per processor), memory and swap,
  network (all interfaces but the loopback). Disks tab: bytes read and written by the physical
  disks, and the mounted filesystems of devices. The size of a network filesystem is not
  asked, so a server that does not answer never stops the window.
- Setting `sysmon.interval_ms` (not in the package database: 2000; kept between 500 and 60000).
- One instance. Ctrl+Shift+Escape opens it (ede-core `data/defaults.sql`).

## Pending

- The graphs have no names for screen readers beyond the text above them, and the columns are
  sorted only with the pointer.
- No temperatures, no GPU, no tree of processes, no "stop/continue".
- The CPU and memory applets of the panel do not open it.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.22 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
