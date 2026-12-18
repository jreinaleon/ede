#!/usr/bin/env bash
# Usage: no-x11.sh [DIR]   (default: the current directory)
# Looks for X11 code in the sources under DIR. Run it inside a component, or over the whole
# tree after `git submodule update --init`.
#
# WHY THIS EXISTS: EDE 3.0 is Wayland only (Jose, 2026-12-16): no X11 code and no XWayland.
# Old code recovered from EDE 1.x and 2.x is full of it (X11/Xlib.h, FL/x.H, XOpenDisplay...).
# DO NOT add exemptions to make a change pass; port the code. The original sources kept for
# history under original/ and tools/legacy/ are not checked.
set -u
dir=${1:-.}
cd "$dir" || exit 2
pat='#\s*include\s*[<"](X11/|FL/x\.H|GL/glx\.h|xcb/)|XOpenDisplay|fl_display|fl_xid|fl_window\b|XInternAtom'
hits=$(grep -rnIE --include='*.c' --include='*.cpp' --include='*.cc' --include='*.h' --include='*.hpp' \
        --include='*.cxx' --include='*.H' --include='*.fl' --exclude-dir=.git --exclude-dir=build \
        --exclude-dir=original --exclude-dir=legacy -e "$pat" . || true)
if [ -n "$hits" ]; then
  echo "no-x11: X11 code found:"
  echo "$hits" | head -40
  n=$(echo "$hits" | wc -l); [ "$n" -gt 40 ] && echo "no-x11: ... and $((n - 40)) more"
  exit 1
fi
echo "no-x11: OK"
