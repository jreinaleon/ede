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

## Settings that are still in files

Not in the database yet (checked 2026-12-24); `ede-db` does not see them.

| File (in `~/.config/ede/`) | What | Written by | Read by |
|---|---|---|---|
| `ede-settings.conf` | theme, fonts, colours, icons of the windows | `ede-appearance` | every `edelib::Window` |
| `ede-launch.conf` | preferred applications, last command | `ede-preferred-applications`, `ede-launch` | `ede-launch`, `ede-ide` |
| `ede-idle.conf` | screen lock and power saving | `ede-screensaver-conf` | `ede-idle` |
| `ede-keyboard.conf` | country flag of the panel, layout | `ede-keyboard-conf` | the keyboard applet |
| `ede-files.conf` | view and window of the file manager | `ede-files` | `ede-files` |
| `ede-ide.conf` | preferences of the IDE | `ede-ide` | `ede-ide` |

