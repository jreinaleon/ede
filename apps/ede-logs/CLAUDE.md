# ede-logs

The log viewer of EDE: the messages of the system and of the session, with filters, a search
and a live view (catalogue no. 25). New (2026-12-23). It is a front end of `journalctl` and
changes nothing.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- nlohmann-json (build only)
- at run time: `journalctl` (systemd); without it the window says so.

## Build

`tools/build.sh ede-logs` from the root of `ede`; tests with `--tests`.

## Specification

- `core/journal.{h,cpp}`: the arguments of `journalctl -o json`, the parser and the reader (a
  child process read without blocking, no shell). No window; tested by
  `tests/test_journal.cpp`.
- Filters: period (this boot, previous boot, all), level (all, notices and worse, warnings and
  errors, errors only), origin (everything, the system, my session, the kernel), one program
  ("Only this program", by `SYSLOG_IDENTIFIER`) and a text in the message, upper and lower
  case alike.
- "Follow new messages" shows what arrives. It is off for the previous boot.
- The list has time, program and message, the newest at the bottom; errors are red, warnings
  orange. The pane below has the whole message and its fields.
- Copy (the button, or Ctrl+C in the list) copies one line. "Save..." writes the messages shown
  to a file that only the user can read. F5 reads again, Ctrl+F goes to the search, Escape
  clears it or closes.
- Without the right to read the whole journal (groups `adm` or `systemd-journal`) only the
  user's messages are shown and the status line says why. There is no privileged helper.
- Setting `logs.max_messages` (not in the package database: 5000; kept between 100 and
  100000): the newest messages asked for.
- Only some fields are asked for, so the memory dump of a crashed program is never read.

## Traps of journalctl (seen with 255)

- With `--grep` and `--lines` the output comes newest first: the list sorts by time.
- With `--grep` and `--follow` nothing that already exists is printed. Following and searching
  takes two runs: the search, then `--follow --since=<start>` filtered by this program.
- To try the program without a journal: write one with `systemd-journal-remote` and put in
  `PATH` a `journalctl` script that adds `--directory=`.

## Pending

- No list of older boots than the previous one, no time range, one program at a time and only
  one selected line.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ Test 6.28 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
