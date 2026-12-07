#!/usr/bin/env python3
# To Lower: converts the selection (or the whole document) to lower case.
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import sys
sys.stdout.write(sys.stdin.read().lower())
