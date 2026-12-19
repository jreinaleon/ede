# Language

- **Everything that is pushed to GitHub is in English**: code, comments, commit messages, branch names, `CLAUDE.md` files and every document, `docs/` included (Jose's decision, 2026-12-17).
- The only exception is the **translations of the desktop and of the compositor** (the message catalogues the user sees), which are in each language.
- Existing Spanish documents are not hunted down: **each document is translated whole into English when it next needs to be touched**. If translating changes its file name, update every link that points to it.
- Conversation with Jose is in Spanish. Claude's memory notes are in Spanish too.
- `tools/check/english.sh` flags accented letters and Spanish punctuation in the files of this repository; translation catalogues (`*.po`) are exempt.

## Exceptions checked by `tools/check/english.sh`

Agreed by Jose on 2026-12-19; `english.sh` implements exactly these and nothing more:

- **Translated keys of desktop and directory files**: a line `Key[locale]=value` in a `*.desktop` or `*.directory` file is a translation and is not checked. The English value is the one without a locale suffix. The test data of the start menu (`tests/data/`) keeps its localized names on purpose: the test checks that they are read.
- **Proper names**: the name `José Romildo` (author in `base/ede-core/ChangeLog`) is allowed. Names are not translated.
- Translation catalogues (`*.po`, `*.pot`) and binary files are exempt, as before.

Any other Spanish text is flagged. Translate it rather than adding a file to the exemptions.
