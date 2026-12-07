#!/usr/bin/env python3
# Strip Trailing Spaces: removes blanks at the end of every line of the
# selection (or the whole document).
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import sys
text = sys.stdin.read()
sys.stdout.write("\n".join(line.rstrip(" \t") for line in text.split("\n")))
