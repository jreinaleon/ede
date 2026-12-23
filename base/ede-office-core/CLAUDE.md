# ede-office-core

What the EDE office tools (Writer is `apps/ede-writer`, the spreadsheet `apps/ede-sheet`) have in common with no window: CSV, spreadsheet formulas, and Markdown to HTML with CSV tables and charts. Text in, text out: no FLTK, no edelib, no settings.

Component of EDE Desktop 3.0 (C++23). The common rules are in `docs/` of the `jreinaleon/ede` repository.

## Depends on

- ede-core (only its CMake rules: find_package(ede-core))
- cmark (Debian `libcmark-dev`)
- gnuplot (Debian `gnuplot-nox`), optional at run time: without it a chart is shown as a table

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build && cmake --install build
```

Or `tools/build.sh ede-office-core` from the root of `ede`. `-DEDE_OFFICE_CORE_SANITIZE=ON` builds with ASan and UBSan.

## Specification

`find_package(ede-office-core REQUIRED)` gives two shared libraries, namespace `ede`:

- `ede::edesheet` (`csv.h`, `sheet.h`): CSV with comma and decimal point whatever the locale; formulas with `+ - * /`, parentheses, references (with `$`), ranges, `SUM`/`SUMA`, `AVG`/`MEDIA`; errors such as `#DIV/0!` and `#CYCLE!` are the value of the cell. `sheet_evaluate()` evaluates the whole sheet each time. `formula_shift()` and `formula_adjust()` rewrite the references of a formula that is copied, or whose sheet gains or loses rows and columns.
- `ede::edemark` (`markdown.h`): Markdown to the HTML that `Fl_Help_View` understands. A line that is only a link to a CSV file is a table (`[Title](data.csv)`) or a chart (`"bar"`, `"line"`; size in `MarkdownOptions`). With an absolute `document_dir` the pictures of the folder get absolute paths.

Security of `edemark`: it reads only regular files in the folder of the document (no symbolic links, at most 1 MB), drops raw HTML, turns links into underlined text, and starts gnuplot without a shell, with cleaned texts and a limit of 10 seconds. The limits in the code are safeguards, not settings.

`edesheet-eval FILE.csv` (installed) prints a CSV file with its formulas evaluated. `mdview` (built, not installed, not translated) shows a document in an `Fl_Help_View`: `build/tests/mdview tests/demo/report.md`.

Messages have a text domain of their own (`ede-office-core`, bound in `Tr.h`), because the program that uses the libraries has another one.

## Pending

- `ede-mail` uses the CSV of `ede::edesheet` for its address book; `ede-writer` uses `ede::edemark`; `ede-sheet` uses `ede::edesheet`.
- `markdown_to_html()` waits for gnuplot, up to 10 seconds for each chart: call it outside the FLTK loop (`ede-writer` uses a thread).
- The caller owns `chart_dir` and removes it; the files stay if `mdview` is killed.
- `Fl_Help_View` crashes when the link callback returns NULL for an image (seen on FLTK `master`): `mdview` sets no callback, and Writer must not return NULL.

## Tests

- `ctest`: `sheet` (CSV, numbers, formulas, errors, cycles, a chain of 100000 cells, independence of the locale if es_ES.UTF-8 is installed) and `markdown` (tables, hostile paths and texts, charts if gnuplot is installed).
- ⬜ On the real screen: through `ede-writer` (test 6.46).

## Rules

- Code comments and commit messages in English.
- If anything in this file (state, pending) changes, update it in the same commit.
