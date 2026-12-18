# Language

- **Everything that is pushed to GitHub is in English**: code, comments, commit messages, branch names, `CLAUDE.md` files and every document, `docs/` included (Jose's decision, 2026-12-17).
- The only exception is the **translations of the desktop and of the compositor** (the message catalogues the user sees), which are in each language.
- Existing Spanish documents are not hunted down: **each document is translated whole into English when it next needs to be touched**. If translating changes its file name, update every link that points to it.
- Conversation with Jose is in Spanish. Claude's memory notes are in Spanish too.
- `tools/check/english.sh` flags accented letters and Spanish punctuation in the files of this repository; translation catalogues (`*.po`) are exempt.
