#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Inside tools/test/env.sh, after build.sh: runs the tests of every component and says which fail.
set -u
export EDE_VINPUT=${EDE_VINPUT:-/root/vinput} XDG_RUNTIME_DIR=/tmp/xrt
export LD_LIBRARY_PATH=/root/p/lib:/usr/local/lib PATH=/root/p/bin:$PATH
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
failed=0
for d in "${BUILD_DIR:-/root/build}"/*/; do
	[ -f "$d/CTestTestfile.cmake" ] || continue
	out=$(ctest --test-dir "$d" --output-on-failure --timeout 120 2>&1)
	rc=$?
	echo "== $(basename "$d"): $(echo "$out" | grep -E 'tests passed|No tests were found|tests failed' | head -1)"
	[ $rc -eq 0 ] || { failed=1; echo "$out" | tail -30; }
done
exit $failed
