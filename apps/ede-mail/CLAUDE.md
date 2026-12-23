# ede-mail

The mail program of EDE: several accounts, IMAP and SMTP, plain text, password or OAuth 2.0. New (2026-12-22); the catalogue had left mail to external programs, Jose asked for one of its own.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)), ede-editor-core (the editor of the message being written), ede-office-core (CSV of the address book)
- GMime 3, libcurl (SMTP and OAuth tokens), OpenSSL (IMAP), nlohmann-json; libsecret optional
- A keyring (Secret Service) to remember passwords and OAuth sign-ins between starts; `ede-launch` opens the browser to sign in

## Build

`tools/build.sh ede-mail` from the root of `ede`; tests with `--tests`.

## Specification

- `core/`, with no window: `imap` (own client of the needed subset, TLS with certificate and name checked, or STARTTLS; unencrypted only to this computer), `message` (GMime), `smtp` (libcurl), `secret` (keyring), `contacts`. Tests: `tests/test_mail.cpp`, and `tests/test_imap.cpp` against a private dovecot and a small SMTP server (skipped without dovecot). `-DEDE_MAIL_SANITIZE=ON` builds with ASan and UBSan.
- All network work runs in a second thread; every call has a time limit.
- Accounts in EDE's `Db`: `mail.accounts` lists their numbers, each with keys `mail.account.N.*` (name, address, `auth` password/google/microsoft, `client_id`, `client_secret`, the two servers, `save_sent`). Account 0 is the old single one, keys `mail.*`. For all of them: `mail.fetch_count` (200), `mail.check_minutes` (5). Menu Mail: settings, add, remove, sign in again. With several accounts the folder column has a heading for each and the writing window a "From" choice.
- Passwords and OAuth refresh tokens are never in `Db`: keyring (libsecret) when there is one, else kept while the program runs.
- OAuth (`core/oauth`): authorization code with PKCE in the user's browser, coming back to a port of this computer (RFC 8252), then `XOAUTH2` for IMAP and SMTP. Providers: Google and Microsoft. The client ID (and Google's "secret") is the user's own registration, written in the account settings; none is built in.
- Folders, list of the newest messages (unread in bold), reading (plain text; HTML is turned into text, nothing is loaded from the network), attachments (saved only by hand), write, reply, reply all, forward, delete (to the trash folder), attach files (25 MB).
- Addresses written to are remembered in `$XDG_DATA_HOME/ede/contacts.csv` (`name,address`, editable by hand).
- `ede-mail ADDRESS` or `mailto:` link (subject, body and cc only).

## Pending

- OAuth has never been tried against Google or Microsoft, only against a stand-in and dovecot.
- Only the folder shown is checked for new mail; other accounts show their folders.
- Gmail keeps its own copy of what is sent (the copy is unticked when Google is chosen).

## Getting a client ID (the user does it once)

- Google: console.cloud.google.com, new project, OAuth consent screen (external, yourself as user), Credentials, OAuth client ID of type "Desktop app": copy ID and secret. While the consent screen is in "testing", Google ends the sign-in after 7 days; publishing it (unverified, with a warning page) avoids that.
- Microsoft: entra.microsoft.com, App registrations, new (accounts of any directory and personal ones), platform "Mobile and desktop applications" with redirect `http://localhost`; delegated permissions `IMAP.AccessAsUser.All`, `SMTP.Send`, `offline_access`. No secret.

- No search, no moving between folders, no drafts, no offline copy, no notification of new mail.
- Only the newest messages of a folder are listed.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## Tests in the VM

- Headless (sway, Spanish, 2026-12-22, against a local dovecot, unencrypted): password, folders, list, reading with an attachment, reply and send, copy in Sent.
- ⬜ On the real screen with a real account: TLS, the keyring, settings window, attachments both ways, delete, forward.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
