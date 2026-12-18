# Versions, licences and file headers

**Status:** decided by Jose on 2026-12-18. Done so far (2026-12-18): `COPYING` in the program repositories, the `$Id$` stamps removed, the SPDX headers with `REUSE.toml` and `LICENSES/`, and the `reuse lint` job in the CI. **Not done yet:** the versions (2.99.0, `--version`, the third digit from git) and `tools/check/version-traces.sh`; do not change versions one component at a time.

## Versions
- Everything starts at `2.99.0`, including `ede-compositor`. An odd minor is development, an even minor is a release with a maintenance branch (`2.99.x` → `3.0.x` release → `3.1.x` development → `3.2.x` …).
- **All components share the same `x.y` in a given release; only the third digit differs per component.** It is computed by git, not written: the number of commits since the start tag of the series (`git describe --tags --long --match 'v*.*.0'`). CI needs `fetch-depth: 0`; a tarball without `.git` gets a version file written at release time.
- A version is only ever a **reference to where it is defined**: `project(VERSION)` in `CMakeLists.txt` generates `config.h` and the `.pc` files. It is never written by hand in code or documents. `--version` prints `x.y.z` and exits 0 before opening any window; at run time only `x.y` is shown (About).
- No minimum versions between components while in development (`find_package(ede-core REQUIRED)`); they come back at the first release and feed the `Depends:` lines of the packages.
- A change of series tags every repository and `ede` at once (`tools/new-series.sh`, planned). Jose says when the series changes; Claude handles the third digit.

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
- `tools/check/version-traces.sh` (planned, written together with the pass) flags stamps and version strings that no longer match their definition.
