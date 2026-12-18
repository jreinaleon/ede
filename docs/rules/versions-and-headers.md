# Versions, licences and file headers

**Status:** decided by Jose on 2026-12-18. Done so far (2026-12-18): `COPYING` in the program repositories, the `$Id$` stamps removed, the SPDX headers with `REUSE.toml` and `LICENSES/`, and the `reuse lint` job in the CI. **Done too:** every component is in the series 2.99.0 (`project(... VERSION 2.99.0)`), nobody asks for a minimum version of `ede-core` or `ede-panel-sdk`, and `ede-core` gives the third digit from git (`cmake/EdeVersion.cmake`). Every program answers `--version` with `<name> x.y.z`: `EDE_APPLICATION` does it for the ones that use it (`ede_program()` passes `EDE_PROGRAM_VERSION`), and `ede-calc`, `ede-shutdown`, `ede-output-power`, `ede-tip-compiler`, `ede-compositor` and the five games (`common/Version.h`) do it themselves; the CI of every component checks it (`component.yml`). The About dialog and the bug reports show only the series (`EDE_SERIES`). `ede-compositor` and `ede-games` do not use `ede-core`: their third digit stays 0. **Not done yet:** the start tags `v2.99.0` (`tools/new-series.sh --tags 2.99`, Jose pushes them; until then every third digit is 0) and the repositories `ede-fltk`, `ede-themes` and `ede-files`, which have no CMake project of their own yet.

## Versions
- Everything starts at `2.99.0`, including `ede-compositor`. An odd minor is development, an even minor is a release with a maintenance branch (`2.99.x` → `3.0.x` release → `3.1.x` development → `3.2.x` …).
- **All components share the same `x.y` in a given release; only the third digit differs per component.** It is computed by git, not written: the number of commits since the start tag of the series (`git describe --tags --long --match 'v*.*.0'`). CI needs `fetch-depth: 0`; a tarball without `.git` gets a version file written at release time.
- A version is only ever a **reference to where it is defined**: `project(VERSION)` in `CMakeLists.txt` generates `config.h` and the `.pc` files. It is never written by hand in code or documents. `--version` prints `x.y.z` and exits 0 before opening any window; at run time only `x.y` is shown (About).
- No minimum versions between components while in development (`find_package(ede-core REQUIRED)`); they come back at the first release and feed the `Depends:` lines of the packages.
- A change of series is done by `tools/new-series.sh X.Y` (writes X.Y.0 in the `project()` of every component) and then `tools/new-series.sh --tags X.Y` (prints the commands that tag every repository and `ede`; Jose runs them). Jose says when the series changes; Claude handles the third digit.

## Traces in the code
- No `$Id$`, revision or date stamps, and no hand-written version or modification date in any source file. The date is git's.
- The copyright and licence notices of reused code are kept.
- Own files carry a fixed header: `SPDX-FileCopyrightText: <year> Jose Reina Leon` and `SPDX-License-Identifier: <id>`, checked with `reuse lint` (job `reuse` of `.github/workflows/component.yml`; `reuse-strict: false` only for a repository that waits for a licence to be clarified, and its `CLAUDE.md` says which file).
- A file that already has a copyright notice keeps it, and the header repeats its holder and years (`2006-2013 Sanel Zukan`): the original authors are never replaced. A file with no notice gets `<year of creation> Jose Reina Leon`, a single year, no ranges.
- C and C++ sources carry the header in the file. Everything else (docs, build files, data, icons) is covered by the repository's `REUSE.toml`. `LICENSES/<id>.txt` holds the licence text (`reuse download <id>`), next to `COPYING`.
- A file that comes from another project (FLTK, xdgmime, IceWM, …) is not given our header: its own notice and licence stay, and it is listed in the `CLAUDE.md` of its repository until the licence is clarified or the file is removed.

## Licences
- Programs and the compositor: `GPL-2.0-or-later`. `ede-core` (edelib): `LGPL-2.0-or-later`. No move to GPL 3.
- Every repository has a `COPYING` with its licence (only 4 have one today).
- `tools/check/version-traces.sh [DIR ...]` flags a `project()` that is not in the common series or does not end in `.0`, and a minimum version of an EDE package (in `find_package` or in a document) in a development series.
