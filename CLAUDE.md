# ede-compositor

The EDE Wayland compositor on top of wlroots 0.20, written in **C23** (GPL-2+). Plan, phases and decisions: `ede/docs/08-compositor.md`. Common rules: `ede/docs/00-directrices.md`. Language: documents in Spanish, code, comments and commits in English.

## Status

Phase **8.1.0** (branch `claude/8.1.0`): `src/main.c` opens the backend, the renderer, the allocator and the scene, and waits for SIGINT/SIGTERM. Nothing else yet. Next: 8.1.1 (`tinywl` rewritten: windows, focus, move, resize, VT, exit).

## Build

Needs Debian sid (wlroots 0.20): `gcc cmake ninja-build pkgconf libwlroots-0.20-dev libwayland-dev` (plus `libasan8 libubsan1` for the sanitizers and `clang-tidy`).

```
cmake -S . -B build -G Ninja -DEDE_WERROR=ON      # also -DEDE_SANITIZE=ON (use -DCMAKE_BUILD_TYPE=Debug) or -DEDE_ANALYZER=ON
cmake --build build && ctest --test-dir build --output-on-failure
clang-tidy -p build src/*.c
```

Options: `EDE_WERROR`, `EDE_SANITIZE` (ASan + UBSan), `EDE_ANALYZER` (`gcc -fanalyzer`). The test runs the binary with `--init-only` on the headless backend and the pixman renderer.

## Rules

- Security measures: section 5.1 of `08-compositor.md`, all in `CMakeLists.txt`. Dependencies come through pkg-config `IMPORTED_TARGET` (SYSTEM includes), so warnings and clang-tidy only look at our code.
- Every allocation and every system call is checked; strings always with a length; what arrives through the socket is untrusted.
- Each `wl_listener` is removed explicitly in the function that destroys its object.
- Nothing configurable in the code (see `00-directrices.md`): only safeguards.
- `main` stays empty of reimplementation work until the plan says so; work goes in `claude/<topic>` branches (never push to `main`).

## Tests

- 8.1.0: `ctest` (headless init), also under ASan/UBSan. Real session and nested tests start with 8.1.1.
