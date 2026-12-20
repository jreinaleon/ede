// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Small INI file reader and writer ("[group]" and "key=value" lines).
//
// Keeps the order of groups and keys. Comment lines (# or ;) are kept when
// the file is saved again. Values are stored as written: no quoting.
#pragma once

#include <string>
#include <vector>

namespace glimmer {

class IniFile {
public:
    bool load(const std::string &path);
    bool save(const std::string &path) const;  // creates parent directories
    void parse(const std::string &text);
    std::string to_string() const;

    bool has(const std::string &group, const std::string &key) const;
    std::string get(const std::string &group, const std::string &key,
                    const std::string &fallback = {}) const;
    int get_int(const std::string &group, const std::string &key, int fallback) const;
    bool get_bool(const std::string &group, const std::string &key, bool fallback) const;

    void set(const std::string &group, const std::string &key, const std::string &value);
    void set_int(const std::string &group, const std::string &key, int value);
    void set_bool(const std::string &group, const std::string &key, bool value);
    void remove_key(const std::string &group, const std::string &key);
    void remove_group(const std::string &group);

    std::vector<std::string> groups() const;
    std::vector<std::string> keys(const std::string &group) const;

private:
    struct Line {
        std::string key;    // empty for comments and blank lines
        std::string value;  // or the raw comment text
    };
    struct Group {
        std::string name;
        std::vector<Line> lines;
    };
    std::vector<Group> groups_;  // groups_[0] may have an empty name

    Group *find_group(const std::string &name);
    const Group *find_group(const std::string &name) const;
};

}  // namespace glimmer
