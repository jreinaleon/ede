# ede-archive

The archive manager of EDE: view, extract and create (catalogue no. 13). New (2026-12-23).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- at run time: `bsdtar` (`libarchive-tools`) and, optional, `7zz` or `7z` (`7zip`): without it
  there are no passwords and encrypted archives can't be opened.

## Build

`tools/build.sh ede-archive` from the root of `ede`; tests with `--tests`.

## Specification

- Toolbar (`edelib::ToolBar`, with icons): new, open, extract, up.
- `ede-archive [ARCHIVE]`; `ede-archive --add FILE...` opens the dialog of a new archive.
- View: folders as folders (double click, Enter, Backspace), size and date. Reads what bsdtar or
  7z read (zip, 7z, rar, tar and compressed tar, iso, cab, deb, rpm, single compressed files...).
- Extract everything or the selection to a chosen folder. Several things at the top of the
  archive go into a folder named after it. Nothing is replaced without asking (keep both /
  replace / cancel); a folder is never removed to put something else in its place. Extraction is
  done into a temporary folder inside the destination and moved into place when it ends, so a
  cancelled one leaves nothing.
- Create `.tar.gz`, `.tar.xz`, `.tar.zst`, `.tar.bz2`, `.tar`, `.zip` and `.7z`; password for
  `.zip` (AES-256) and `.7z` (names encrypted too). Links are stored as links. The archive is
  written aside and moved into place when it is whole.
- bsdtar does the work; 7z lists zip, 7z and rar (it says what is encrypted), takes passwords
  and is tried when bsdtar fails.

## Safety

- No shell. A password goes to the standard input of 7z, never in the arguments.
- Commands run in a session of their own with no terminal. **bsdtar with an encrypted archive
  and no terminal asks for the passphrase for ever**: the job kills it when the question appears.
- bsdtar runs without `-P` (refuses `..`, absolute names and writing through links) and without
  keeping owners or permissions. 7z is told to leave every link of the listing out (the user is
  told). Entries with unsafe names are not shown.
- `core/` (formats, listings, commands, jobs, moving into place) has no window and is tested by
  `tests/test_archive.cpp` with the real tools.

## Pending

- No adding to or deleting from an existing archive, no opening a file of an archive without
  extracting it, no drag out of the window.
- ede-files has no "Compress" or "Extract here" in its menu.
- No progress bar (only "Extracting..." and Cancel); no limit for the size of what is
  extracted (a "zip bomb" fills the disk; Cancel stops it).
- Names that are not UTF-8 in old zip files are shown and may be extracted wrong.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- ⬜ On the real screen (Debian sid): open zip, tar.gz, 7z and rar; extract all and a
  selection; files that are there already; create with and without password; "Open with" from
  the file manager; drop of files.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
