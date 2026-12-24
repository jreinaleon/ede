# Databases of EDE

Every SQLite database the project creates. All of them go through `edelib::Db` and share one
schema (`base/ede-core/data/schema.sql`, version 1: `settings` and `bindings`). Add a row here
when a new one appears. Merging them is to be studied later (Jose, 2026-12-21).

| Database | What it holds | Written by | Read by |
|---|---|---|---|
| `<prefix>/share/ede/ede.db` | package defaults, from `data/defaults.sql` | the build (`ede-db-build`) | every program that uses `Db` |
| `~/.config/ede/ede.db` | what the user changed | the settings tools | the same, on top of the defaults |
| `<greeter prefix>/etc/ede/greeter.db` | the login screen (`bindings` unused) | `ede-login-admin` (root) | `ede-greeter`, `ede-login-conf` |

Not databases: `/etc/greetd/config.toml` (format of greetd) and
`/var/lib/greetd/ede-greeter.state` (last user and session: notes of the greeter, not settings),
`~/.local/share/ede/calendar.ics` (events of `ede-calendar`, iCalendar) and
`~/.local/share/ede/contacts.csv` (addresses of `ede-mail`): data of the user, exchanged with other
programs, so kept in their usual formats.

## Keys: types and limits

The package database has a third table, `keys` (`base/ede-core/data/keys.sql`): type, limits,
choices and meaning of every key, or of a family of keys (`output.*.scale`). `ede-db` shows and
checks values with it, and `ede-db-build` fails if a default of `defaults.sql` has no row or breaks
it. **A new key, or a new limit in the program that reads it, changes `keys.sql` in the same
commit.** `bindings` and `greeter.db` are not covered.

## No settings in files

Since 2026-12-24 every setting of EDE is in these databases; the old `.conf` files
(`ede-settings`, `ede-launch`, `ede-idle`, `ede-keyboard`, `ede-files`, `ede-ide`) are neither
read nor imported. Keys by program: `theme.*` (every window), `preferred.*` and `launcher.*`
(`ede-launch`), `idle.*` (`ede-idle`, a script: it reads them with `ede-db get`),
`panel.keyboard_flag`, `files.*`, `ide.*`. A new setting is a new key, never a new file. A
build of `ede-ide` without `edelib` still uses `ede-ide.conf`.
