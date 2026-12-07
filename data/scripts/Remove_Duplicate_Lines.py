#!/usr/bin/env python3
# Remove Duplicate Lines: keeps the first copy of every line of the
# selection (or the whole document), in the original order.
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import sys
text = sys.stdin.read()
end = "\n" if text.endswith("\n") else ""
seen = set()
out = []
for line in text[: len(text) - len(end)].split("\n"):
    if line not in seen:
        seen.add(line)
        out.append(line)
sys.stdout.write("\n".join(out) + end)
