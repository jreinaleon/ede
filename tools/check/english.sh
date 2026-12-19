#!/usr/bin/env bash
# Flags Spanish text in the tracked files of this repository.
#
# WHY THIS EXISTS: everything pushed to GitHub is in English (Jose, 2026-12-17); the only
# exception is the translations of the desktop and of the compositor. A Spanish sentence is
# the easiest thing to push by accident, because the conversation with Jose is in Spanish.
#
# It is a HEURISTIC: it looks for letters and marks that English does not use (accented
# vowels, n with tilde, inverted ? and !). It cannot see Spanish written without them, so it
# does not replace reading what you write. Translation catalogues and binary files are exempt.
# DO NOT add a file to the exemptions to make a change pass: translate it. The exemptions are
# the ones of docs/rules/language.md (translated keys of .desktop/.directory files, and proper
# names); changing them is a rule change, made with Jose first.
# Whole UTF-8 sequences are matched with an alternation, not a bracket expression: in a locale
# that is not UTF-8 a bracket compares single bytes and would also match symbols such as the
# plus-minus sign or arrows, which share bytes with the accented letters.
export LC_ALL=C
# Written as UTF-8 byte escapes so that this file does not match its own check.
pat=$'(\xc3\xa1|\xc3\xa9|\xc3\xad|\xc3\xb3|\xc3\xba|\xc3\xb1|\xc3\x81|\xc3\x89|\xc3\x8d|\xc3\x93|\xc3\x9a|\xc3\x91|\xc2\xbf|\xc2\xa1)'
set -u
# A proper name: its letters are not Spanish text (see docs/rules/language.md).
name="Jos$(printf '\xc3\xa9') Romildo"
cd "$(git rev-parse --show-toplevel)" || exit 2
fail=0
while IFS= read -r f; do
  [ -f "$f" ] || continue
  case "$f" in
    *.po|*.pot|*.png|*.jpg|*.jpeg|*.xpm|*.svg|*.gif|*.ico|*.tar|*.gz|*.xz|*.zip|*.ttf|*.otf) continue ;;
  esac
  # Exempt lines (docs/rules/language.md): translated keys of desktop and directory files,
  # and the proper name below.
  case "$f" in
    *.desktop|*.directory) keep() { grep -vE '^[A-Za-z][A-Za-z0-9-]*\[[^]]+\]=' -- "$f"; } ;;
    *) keep() { cat -- "$f"; } ;;
  esac
  n=$(keep | sed "s/$name//g" | grep -cE "$pat" || true)
  if [ "$n" -gt 0 ]; then
    echo "english: $f has $n line(s) with Spanish characters"
    fail=1
  fi
done < <(git ls-files)
[ "$fail" -eq 0 ] && echo "english: OK"
exit "$fail"
