#!/usr/bin/env python3
# Word Count: shows the number of lines, words and characters of the
# selection (or the whole document).
# glimmer-output: message
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import os
import sys
text = sys.stdin.read()
scope = "Selection" if os.environ.get("GLIMMER_SELECTION") == "1" else "Document"
lines = text.count("\n") + (0 if text.endswith("\n") else 1)
print("%s: %d lines, %d words, %d characters" % (scope, lines, len(text.split()), len(text)))
