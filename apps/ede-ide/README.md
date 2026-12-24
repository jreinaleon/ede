# ede-ide

Formerly `ede-glimmer`. A code editor for EDE Desktop 3.0
written in C++ with FLTK 1.4. It follows **Glimmer**, the GNOME code editor
by Chris Phelps (1999-2002), and reads Glimmer's own language definitions.

## Features

- Tabs with any number of files: close button, middle click,
  Ctrl+Page Up/Down, moving tabs, Alt+1..9 in the Window menu, files
  dropped on the editor; several main windows.
- Syntax highlighting from Glimmer `.lang` files (38 languages: the 29 of
  Glimmer 1.2, updated, plus CMake, Markdown, JSON, Diff, INI, CSS, YAML,
  Go, Rust and Lua), several colour schemes, line numbers, current line,
  matching brackets, right margin, line wrapping, zoom.
- Editing: undo/redo, bookmarks (Ctrl+B, Alt+Up/Down), clear line, to
  start, to end (Ctrl+D, Ctrl+K), select line/word, indent/unindent
  (Tab/Shift+Tab on a selection), toggle comments (Ctrl+/), automatic
  indentation, smart Home, match bracket (Ctrl+M).
- Search bar with match case, whole word and regular expressions, replace
  and replace all (also in the selection); go to line with `N`, `N:C`,
  `+N` and `-N` (Ctrl+I); manual pages in a tab.
- Insert: file, colour, output of a command, filter the selection through
  a command (`indent -kr`, `sort`...), ChangeLog entry, date, names,
  e-mail, GPL and LGPL notices in the comment style of the language.
- Build menu: compile (F9), debug and execute (F5) per language, in the
  output panel or in a terminal; click an error, or F8/Shift+F8, to go to
  it. The commands can be changed per language.
- Scripts menu with external scripts (Python versions of Glimmer's
  scripts are included).
- Printing with syntax colours, sessions, recent files, preferences,
  per-document properties (language, indentation, line endings,
  encoding). Files that are not UTF-8 are read and saved back as
  Windows-1252; CRLF and CR line endings are kept.

## Building

ede-ide is a component of EDE Desktop 3.0 (the `jreinaleon/ede` tree, folder
`apps/ede-ide`). It builds in two ways:

- **With EDE** (ede-core installed, as `tools/build.sh ede-ide` does): EDE's
  patched Wayland-only FLTK, edelib for EDE's preferred terminal, and the
  third digit of the version from git.

  ```sh
  cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
  cmake --build build && ctest --test-dir build && cmake --install build
  ```

- **On its own**, against any FLTK 1.4 (`fltk-config` in `PATH`, or
  `-DFLTK_CONFIG=/path/to/fltk-config`), without edelib:
  `sudo apt install cmake g++ libfltk1.4-dev libpcre2-dev`, then the same
  commands without `CMAKE_PREFIX_PATH`.

ede-ide has no X11 code of its own and runs as a native Wayland client.
Commands run "in a terminal" use EDE's preferred terminal, else foot (or
alacritty, kitty, wezterm, konsole...), never xterm.

PCRE2 is optional but makes the highlighting many times faster.

CMake options:

| Option | Default | Meaning |
|---|---|---|
| `EDE_IDE_WITH_PCRE2` | `AUTO` | Use PCRE2 for highlighting (`AUTO`, `ON`, `OFF`) |
| `FLTK_CONFIG` | from `PATH` | The `fltk-config` to use (only without ede-core) |
| `EDE_IDE_SANITIZE` | `OFF` | Build with AddressSanitizer and UBSan |

## Files

- The `ide.*` keys of the EDE configuration database (`ede-db list ide`): preferences and build commands. Without edelib: `~/.config/ede/ede-ide.conf`.
- `~/.config/ede/ede-ide/`: recent files, last session, sessions.
- `~/.local/share/ede-ide/languages/`: your own `.lang` files.
- `~/.local/share/ede-ide/scripts/`: your own scripts.

## Language definitions

The format is Glimmer's: `<syntax-items>` with start and end regular
expressions (comments, strings), `<pattern-items>` with one expression
(keywords, numbers) and `<embedded-items>`. The expressions use Glimmer's
syntax, where `\(`, `\|` and `\)` are the operators. ede-ide adds
these elements to `<settings>`:

```xml
<line-comment>//</line-comment>
<block-comment-start>/*</block-comment-start>
<block-comment-end>*/</block-comment-end>
<indent-after>{[ \t]*$</indent-after>
```

Build commands use `%f` (file name), `%p` (full path), `%d` (folder), `%n`
(name without extension), Glimmer's `%1`, `%2`, `%3`, and `%term%` at the
start to run in a terminal.

## Scripts

A script is any program in a scripts folder. It reads the selection (or
the whole document) on standard input and gets `GLIMMER_FILE`,
`GLIMMER_LANGUAGE`, `GLIMMER_LINE`, `GLIMMER_COLUMN`, `GLIMMER_SELECTION`
and `GLIMMER_TAB_WIDTH`. A comment near the top says what to do with the
output:

```sh
# glimmer-output: replace   (or insert, new, message, none)
```

## License

GPL version 2 or later, like Glimmer and EDE.
