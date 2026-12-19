-- EDE configuration schema, version 1.
-- The same schema is used by the package database (read only, made at build time
-- from defaults.sql) and by the user's database (only what the user changed).
-- This file is the single source: the build embeds it in libedelib (DbSchema.h).

CREATE TABLE settings (
    key   TEXT NOT NULL PRIMARY KEY CHECK (length(key) BETWEEN 1 AND 128),
    value TEXT NOT NULL CHECK (length(value) <= 1024)
) STRICT, WITHOUT ROWID;

-- combo: modifiers and key joined by '+', e.g. 'Ctrl+Alt+F1' or 'Alt+Button1'.
-- action: what to do, e.g. 'switch-vt' or 'exec'. In the user's database an empty
-- action hides the binding of the same combo in the package database.
CREATE TABLE bindings (
    combo  TEXT NOT NULL PRIMARY KEY CHECK (length(combo) BETWEEN 1 AND 128),
    action TEXT NOT NULL CHECK (length(action) <= 64),
    arg    TEXT NOT NULL DEFAULT '' CHECK (length(arg) <= 512)
) STRICT, WITHOUT ROWID;

PRAGMA user_version = 1;
