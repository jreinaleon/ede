// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "IniFile.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace glimmer {

namespace {

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos)
        return {};
    size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

}  // namespace

IniFile::Group *IniFile::find_group(const std::string &name) {
    for (auto &g : groups_)
        if (g.name == name)
            return &g;
    return nullptr;
}

const IniFile::Group *IniFile::find_group(const std::string &name) const {
    for (const auto &g : groups_)
        if (g.name == name)
            return &g;
    return nullptr;
}

void IniFile::parse(const std::string &text) {
    groups_.clear();
    groups_.push_back({"", {}});
    std::istringstream in(text);
    std::string raw;
    while (std::getline(in, raw)) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            groups_.back().lines.push_back({"", raw});
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            std::string name = trim(line.substr(1, line.size() - 2));
            Group *g = find_group(name);
            if (!g) {
                groups_.push_back({name, {}});
            } else if (g != &groups_.back()) {
                // Repeated group: move it to the end so new keys follow it.
                Group copy = *g;
                groups_.erase(groups_.begin() + (g - groups_.data()));
                groups_.push_back(std::move(copy));
            }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            groups_.back().lines.push_back({"", raw});
            continue;
        }
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        // Last value wins for repeated keys.
        bool replaced = false;
        for (auto &l : groups_.back().lines) {
            if (l.key == k) {
                l.value = v;
                replaced = true;
            }
        }
        if (!replaced)
            groups_.back().lines.push_back({k, v});
    }
}

bool IniFile::load(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        groups_.clear();
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    parse(ss.str());
    return true;
}

std::string IniFile::to_string() const {
    std::string out;
    bool first = true;
    for (const auto &g : groups_) {
        if (!g.name.empty()) {
            if (!first && !out.empty() && out.back() == '\n' &&
                (out.size() < 2 || out[out.size() - 2] != '\n'))
                out += '\n';
            out += "[" + g.name + "]\n";
        }
        for (const auto &l : g.lines) {
            if (l.key.empty())
                out += l.value + "\n";
            else
                out += l.key + "=" + l.value + "\n";
        }
        first = false;
    }
    return out;
}

bool IniFile::save(const std::string &path) const {
    std::error_code ec;
    std::filesystem::path p(path);
    if (p.has_parent_path())
        std::filesystem::create_directories(p.parent_path(), ec);
    // Write to a temporary file first so a crash never truncates the file.
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f)
            return false;
        f << to_string();
        if (!f)
            return false;
    }
    std::filesystem::rename(tmp, path, ec);
    return !ec;
}

bool IniFile::has(const std::string &group, const std::string &key) const {
    const Group *g = find_group(group);
    if (!g)
        return false;
    for (const auto &l : g->lines)
        if (l.key == key)
            return true;
    return false;
}

std::string IniFile::get(const std::string &group, const std::string &key,
                         const std::string &fallback) const {
    const Group *g = find_group(group);
    if (!g)
        return fallback;
    for (const auto &l : g->lines)
        if (l.key == key)
            return l.value;
    return fallback;
}

int IniFile::get_int(const std::string &group, const std::string &key, int fallback) const {
    std::string v = get(group, key);
    if (v.empty())
        return fallback;
    try {
        return std::stoi(v);
    } catch (...) {
        return fallback;
    }
}

bool IniFile::get_bool(const std::string &group, const std::string &key, bool fallback) const {
    std::string v = get(group, key);
    if (v == "true" || v == "1" || v == "yes")
        return true;
    if (v == "false" || v == "0" || v == "no")
        return false;
    return fallback;
}

void IniFile::set(const std::string &group, const std::string &key, const std::string &value) {
    Group *g = find_group(group);
    if (!g) {
        groups_.push_back({group, {}});
        g = &groups_.back();
    }
    for (auto &l : g->lines) {
        if (l.key == key) {
            l.value = value;
            return;
        }
    }
    // New keys go after the last key of the group, before trailing blanks.
    auto it = g->lines.end();
    while (it != g->lines.begin() && std::prev(it)->key.empty() &&
           trim(std::prev(it)->value).empty())
        --it;
    g->lines.insert(it, {key, value});
}

void IniFile::set_int(const std::string &group, const std::string &key, int value) {
    set(group, key, std::to_string(value));
}

void IniFile::set_bool(const std::string &group, const std::string &key, bool value) {
    set(group, key, value ? "true" : "false");
}

void IniFile::remove_key(const std::string &group, const std::string &key) {
    Group *g = find_group(group);
    if (!g)
        return;
    std::erase_if(g->lines, [&](const Line &l) { return l.key == key; });
}

void IniFile::remove_group(const std::string &group) {
    std::erase_if(groups_, [&](const Group &g) { return g.name == group; });
}

std::vector<std::string> IniFile::groups() const {
    std::vector<std::string> out;
    for (const auto &g : groups_)
        if (!g.name.empty())
            out.push_back(g.name);
    return out;
}

std::vector<std::string> IniFile::keys(const std::string &group) const {
    std::vector<std::string> out;
    if (const Group *g = find_group(group))
        for (const auto &l : g->lines)
            if (!l.key.empty())
                out.push_back(l.key);
    return out;
}

}  // namespace glimmer
