#!/usr/bin/env python3
# Sort Lines: sorts the lines of the selection (or the whole document).
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import sys
text = sys.stdin.read()
end = "\n" if text.endswith("\n") else ""
lines = text[: len(text) - len(end)].split("\n")
sys.stdout.write("\n".join(sorted(lines)) + end)
