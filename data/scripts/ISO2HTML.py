#!/usr/bin/env python3
# ISO to HTML: replaces special and non-ASCII characters in the selection
# (or the whole document) with HTML entities. Port of the original script
# by Pablo De Napoli.
# glimmer-output: replace
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
import sys
from html.entities import codepoint2name


def entity(char):
    code = ord(char)
    if char in "\"&<>" or code > 127:
        name = codepoint2name.get(code)
        return "&%s;" % name if name else "&#%d;" % code
    return char


sys.stdout.write("".join(entity(c) for c in sys.stdin.read()))
