// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Preferences.h"

#include "Paths.h"
#include "Settings.h"
#include "ede-ide-config.h"

#include <string>

#if HAVE_EDELIB
#include <edelib/Db.h>
#include <set>
#endif

namespace glimmer {

#if HAVE_EDELIB

namespace {

constexpr const char *PREFIX = "ide.";
constexpr const char *BUILD = "build:";

// "editor", "font" -> ide.editor.font; "build:c", "compile" -> ide.build.c.compile
std::string key_of(const std::string &group, const std::string &name) {
    std::string g = group;
    if (g.rfind(BUILD, 0) == 0) {
        g = "build." + g.substr(6);
        if (g == "build.*")
            g = "build.default";
    }
    return PREFIX + g + "." + name;
}

}  // namespace

void load_preferences(IniFile &ini) {
    edelib::Db db;
    if (!db.open_default())
        return;
    for (const auto &[key, value] : db.list(PREFIX)) {
        const std::string rest = key.substr(4);
        const auto last = rest.rfind('.');
        if (last == std::string::npos)
            continue;
        std::string group = rest.substr(0, last);
        if (group.rfind("build.", 0) == 0) {
            group = BUILD + group.substr(6);
            if (group == "build:default")
                group = "build:*";
        }
        ini.set(group, rest.substr(last + 1), value);
    }
}

// Only what differs from the default is kept, so the database holds the user's changes.
void store_preferences(const IniFile &ini) {
    edelib::Db db;
    if (!db.open_default(true))
        return;

    IniFile defaults;
    Settings().save(defaults);

    std::set<std::string> kept;
    for (const std::string &group : ini.groups()) {
        for (const std::string &name : ini.keys(group)) {
            std::string value = ini.get(group, name);
            const std::string def = defaults.get(group, name);
            if (defaults.has(group, name) && def == value)
                continue;
            // IniFile writes booleans as words; the database has them as 0 and 1.
            if (def == "true" || def == "false")
                value = value == "true" ? "1" : "0";
            const std::string key = key_of(group, name);
            if (db.set(key, value))
                kept.insert(key);
        }
    }
    for (const auto &[key, value] : db.list(PREFIX))
        if (!kept.count(key))
            db.unset(key);
}

#else

void load_preferences(IniFile &ini) { ini.load(config_file()); }
void store_preferences(const IniFile &ini) { ini.save(config_file()); }

#endif

}  // namespace glimmer
