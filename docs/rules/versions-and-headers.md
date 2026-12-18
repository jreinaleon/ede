# Versions, licences and file headers

**Status:** decided by Jose on 2026-12-18; it is applied to all repositories in a single pass that has **not been done yet**. Until then the components keep their old versions; do not start changing them one by one.

## Versions
- Everything starts at `2.99.0`, including `ede-compositor`. An odd minor is development, an even minor is a release with a maintenance branch (`2.99.x` → `3.0.x` release → `3.1.x` development → `3.2.x` …).
- **All components share the same `x.y` in a given release; only the third digit differs per component.** It is computed by git, not written: the number of commits since the start tag of the series (`git describe --tags --long --match 'v*.*.0'`). CI needs `fetch-depth: 0`; a tarball without `.git` gets a version file written at release time.
- A version is only ever a **reference to where it is defined**: `project(VERSION)` in `CMakeLists.txt` generates `config.h` and the `.pc` files. It is never written by hand in code or documents. `--version` prints `x.y.z` and exits 0 before opening any window; at run time only `x.y` is shown (About).
- No minimum versions between components while in development (`find_package(ede-core REQUIRED)`); they come back at the first release and feed the `Depends:` lines of the packages.
- A change of series tags every repository and `ede` at once (`tools/new-series.sh`, planned). Jose says when the series changes; Claude handles the third digit.

## Traces in the code
- No `$Id$`, revision or date stamps, and no hand-written version or modification date in any source file. The date is git's.
- The copyright and licence notices of reused code are kept.
- Own files carry a fixed header: `SPDX-FileCopyrightText: <year> Jose Reina Leon` and `SPDX-License-Identifier: <id>`, checked with `reuse lint`.

## Licences
- Programs and the compositor: `GPL-2.0-or-later`. `ede-core` (edelib): `LGPL-2.0-or-later`. No move to GPL 3.
- Every repository has a `COPYING` with its licence (only 4 have one today).
- `tools/check/version-traces.sh` (planned, written together with the pass) flags stamps and version strings that no longer match their definition.
