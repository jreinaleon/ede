# ede-printers

The printers of EDE (catalogue no. 18): the queues of CUPS, their jobs, and adding a printer. New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- libcups (`libcups2-dev` to build)
- a CUPS server at run time (Debian `cups`); without it the window says so and waits

## Build

`tools/build.sh ede-printers` from the root of `ede`; tests with `--tests`.

## Specification

- List of printers on the left (the default is marked); tabs "Printer" and "Jobs".
- Printer: state, notices, message of the server, location, model, address, jobs waiting, ink or toner levels when the printer tells them. Make default, pause/resume, accept/reject jobs, test page (`/usr/share/cups/data/default-testpage.pdf`, else a line of text), options, remove (asks first).
- Options: paper, sides, colour and quality, those the printer has more than one of. Saved in the server as the `*-default` of the queue.
- Jobs: not completed, or all; cancel, hold, release.
- Add a printer: the devices the server finds (CUPS-Get-Devices) or a typed address; name, description, location; without a driver (IPP Everywhere) or a driver of the server, filtered by words. A queue the server could not give a driver to is removed again.
- `core/printers.{h,cpp}`: IPP requests with libcups, no window. The PPD API (deprecated by CUPS) is not used.
- `worker.{h,cpp}`: the requests run in other threads, so a slow server or printer never stops the window.
- Permission is CUPS's own: on Debian, members of `lpadmin` manage printers. When the server asks for a password, a window asks for user and password (three tries).
- The server is the one of libcups (`CUPS_SERVER`, `client.conf`). Single instance. In the Settings menu (`X-EDE-Settings`).

## Pending

- No printer classes, sharing, user restrictions nor per-printer job history beyond the server's.
- No notification when a job ends or a printer runs out of paper.
- No manual in EDE's help. Its own GitHub repository is not created.

## Tests in the VM

- Cloud (Ubuntu 24.04, CUPS 2.4.7, `ippeveprinter` as the printer, headless sway, Spanish, 2026-12-23; the core also with ASan/UBSan): driverless add by address and from the list found, options, pause, resume, test page reaching the printer, jobs, hold and release, removal question, password window (server over TCP), no server, a printer that is off.
- ⬜ Real printer, on Debian sid (pending-tests 5.20).
- To test without a printer: `ippeveprinter -p 8631 "Test"` and the address `ipp://localhost:8631/ipp/print` (it needs avahi running and IPv6).

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
