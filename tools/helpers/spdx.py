#!/usr/bin/env python3
"""Helper of Claude's cloud session (run once per repository, already applied to all of them).
Adds SPDX headers to the C/C++ sources of one repository and a REUSE.toml for the rest.

usage: spdx.py REPO_DIR LICENSE_ID [--skip PATH ...]

Rules (decided with Jose, 2026-12-18):
 - a file that already has SPDX-License-Identifier is left alone;
 - the existing copyright holders are mirrored as SPDX-FileCopyrightText, never replaced;
 - a file with no copyright notice gets "2026 Jose Reina Leon";
 - a file whose notice names another licence or origin (FLTK, Red Hat, IceWM, ...) is NOT touched
   and is listed, so that Jose decides.
"""
import re, subprocess, sys, pathlib

repo = pathlib.Path(sys.argv[1])
lic = sys.argv[2]
skip = set(sys.argv[sys.argv.index('--skip') + 1:]) if '--skip' in sys.argv else set()

SRC = ('.cpp', '.h', '.c', '.cxx', '.hpp', '.cc')
FOREIGN = re.compile(r'Lesser|Library General|Academic Free|Spitzak|\bFLTK\b|Fast Light|Red Hat|IceWM|LeFebvre|'
                     r'Ohio|Matsumoto|Marko Macek|Blandford|Clasen|Psychosoft|MIT License|\bBSD\b', re.I)
COPY = re.compile(r'Copyright\s*(?:\(c\)|\(C\)|©)?\s*((?:\d{4}\s*[-,]\s*)*\d{4})\s*(?:by\s+)?([^\n*]*?)\s*\.?\s*(?:\*/)?\s*$',
                  re.I)

files = subprocess.run(['git', '-C', str(repo), 'ls-files'], capture_output=True, text=True, check=True).stdout.split('\n')
touched, foreign, other = [], [], []
for rel in filter(None, files):
    if rel in skip or rel.startswith('LICENSES/'):
        continue
    p = repo / rel
    if not rel.endswith(SRC):
        other.append(rel)
        continue
    raw = p.read_bytes()
    try:
        text, enc = raw.decode('utf-8'), 'utf-8'
    except UnicodeDecodeError:
        text, enc = raw.decode('latin-1'), 'latin-1'
    head = '\n'.join(text.split('\n')[:60])
    if 'SPDX-License-Identifier' in head:
        continue
    notice = [l for l in head.split('\n') if re.search(r'copyright|licen[cs]e|\(c\)|©|based on|derived|imported from', l, re.I)]
    if any(FOREIGN.search(l) for l in notice):
        foreign.append(rel)
        continue
    holders = []
    for line in head.split('\n'):
        line = re.sub(r'^[\s*/#]+', '', line)
        m = COPY.match(line)
        if m and m.group(2):
            yrs = re.sub(r'\s+', '', m.group(1)).replace(',', ', ')
            holders.append(f'{yrs} {m.group(2).strip()}')
    if not holders:
        holders = ['2026 Jose Reina Leon']
    hdr = ''.join(f'// SPDX-FileCopyrightText: {h}\n' for h in dict.fromkeys(holders))
    hdr += f'// SPDX-License-Identifier: {lic}\n\n'
    p.write_bytes((hdr + text).encode(enc))
    touched.append(rel)

# Everything that is not a C/C++ source is covered by REUSE.toml (data, docs, build files).
globs = sorted({rel for rel in other if not rel.startswith('COPYING')})
if globs:
    body = 'version = 1\n\n[[annotations]]\npath = [\n' + ''.join(f'  "{g}",\n' for g in globs) + ']\n'
    body += f'precedence = "aggregate"\nSPDX-FileCopyrightText = "2026 Jose Reina Leon"\nSPDX-License-Identifier = "{lic}"\n'
    (repo / 'REUSE.toml').write_text(body)
print(f'{repo.name}: annotated={len(touched)} foreign(skipped)={foreign} covered-by-toml={len(globs)}')
