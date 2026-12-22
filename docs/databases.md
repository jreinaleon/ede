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
