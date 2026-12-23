# ede-editor-core

The base of EDE's text editors, split from `ede-ide` (2026-12-22) so that `ede-ide`, `epad` and the Writer window share it. A static library, `ede::editor`; no program of its own. The C++ namespace stays `glimmer` (the code comes from `ede-ide`, inspired by Glimmer).

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (CMake rules and EDE's FLTK: find_package(ede-core))
- PCRE2 (`libpcre2-dev`), optional: much faster highlighting

`ede-ide` can also add this folder to a build against a plain FLTK 1.4 (without ede-core); nothing of it is installed then.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build && cmake --install build
```

## Contents

- `core/` (no windows): files and encodings (`FileText`), editing operations (`TextOps`), search and replace (`Search`), highlighting (`Highlighter`, `Language`, `Regex`, `RegexConvert`, `Xml`). Tested by `tests/test_editor.cpp`.
- `PadWindow` needs edelib (`ede::edelib_gui`): it is left out of a build against a plain FLTK.
- `ui/`: `Document` (one open file), `EditorWidget`, `FindBar`, `SearchActions` (find and replace of a bar on an editor), `PadWindow` (the whole window of a one-file editor, with its File, Edit, Search and View menus and its toolbar: `epad` is it, `ede-writer` derives from it), `Theme` (colour schemes and fonts), `Ask` (FLTK dialogs over the window the program names with `set_dialog_window()`).
- The `.lang` language definitions belong to `ede-ide`, which installs and loads them; a program that loads none gets plain text. The highlighting tests with real languages are in `ede-ide`.
- `EditorWidget` does not take the function keys: they reach the menus of the window.
- Its messages have their own text domain, `ede-editor-core` (`Tr.h`, `locale/es.po`).

## Rules

- A change here changes `ede-ide`, `epad`, `ede-writer` and `ede-mail` (the editor of a message): build and test them.
- Code comments and commit messages in English. Wayland only.
