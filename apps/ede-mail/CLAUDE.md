# ede-mail

The mail program of EDE: one account, IMAP and SMTP, plain text. New (2026-12-22); the catalogue had left mail to external programs, Jose asked for one of its own.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)), ede-editor-core (the editor of the message being written), ede-office-core (CSV of the address book)
- GMime 3, libcurl (SMTP), OpenSSL (IMAP); libsecret optional

## Build

`tools/build.sh ede-mail` from the root of `ede`; tests with `--tests`.

## Specification

- `core/`, with no window: `imap` (own client of the needed subset, TLS with certificate and name checked, or STARTTLS; unencrypted only to this computer), `message` (GMime), `smtp` (libcurl), `secret` (keyring), `contacts`. Tests: `tests/test_mail.cpp`, and `tests/test_imap.cpp` against a private dovecot and a small SMTP server (skipped without dovecot). `-DEDE_MAIL_SANITIZE=ON` builds with ASan and UBSan.
- All network work runs in a second thread; every call has a time limit.
- Settings in EDE's `Db` (`mail.*`, window Account settings): name, address, the two servers, messages per folder (200), minutes between checks (5), keep a copy of what is sent. The password is never there: it goes to the keyring of the session when there is one (libsecret), else it is asked at each start.
- Folders, list of the newest messages (unread in bold), reading (plain text; HTML is turned into text, nothing is loaded from the network), attachments (saved only by hand), write, reply, reply all, forward, delete (to the trash folder), attach files (25 MB).
- Addresses written to are remembered in `$XDG_DATA_HOME/ede/contacts.csv` (`name,address`, editable by hand).
- `ede-mail ADDRESS` or `mailto:` link (subject, body and cc only).

## Pending

- One account. No OAuth2: servers that only accept it (Outlook.com, Microsoft 365) do not work; Gmail needs an app password and keeps its own copy of what is sent (untick the copy).
- No search, no moving between folders, no drafts, no offline copy, no notification of new mail.
- Only the newest messages of a folder are listed.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-22, against a local dovecot, unencrypted): password, folders, list, reading with an attachment, reply and send, copy in Sent.
- ⬜ On the real screen with a real account: TLS, the keyring, settings window, attachments both ways, delete, forward.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.
