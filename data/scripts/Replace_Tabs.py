#!/usr/bin/env python3
# Replace Tabs: expands tabs to spaces in the selection (or the whole
# document), using the document's tab width.
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import os
import sys
width = int(os.environ.get("GLIMMER_TAB_WIDTH", "8") or 8)
text = sys.stdin.read()
sys.stdout.write("\n".join(line.expandtabs(width) for line in text.split("\n")))
