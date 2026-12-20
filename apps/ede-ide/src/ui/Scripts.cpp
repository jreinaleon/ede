// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Scripts.h"

#include "BuildCommand.h"
#include "Document.h"
#include "Paths.h"

#include <FL/Fl_Text_Buffer.H>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace glimmer {

std::string user_scripts_dir() { return user_data_dir() + "/scripts"; }

ScriptInfo script_info(const std::string &path) {
    ScriptInfo info;
    info.path = path;
    std::string stem = fs::path(path).stem().string();
    for (char &c : stem)
        if (c == '_')
            c = ' ';
    info.title = stem;
    std::ifstream f(path);
    std::string line;
    for (int i = 0; i < 10 && std::getline(f, line); i++) {
        size_t k = line.find("glimmer-output:");
        if (k == std::string::npos)
            continue;
        std::string v = line.substr(k + 15);
        v.erase(0, v.find_first_not_of(" \t"));
        v = v.substr(0, v.find_first_of(" \t\r"));
        if (v == "insert")
            info.output = ScriptOutput::Insert;
        else if (v == "new")
            info.output = ScriptOutput::NewDocument;
        else if (v == "message")
            info.output = ScriptOutput::Message;
        else if (v == "none")
            info.output = ScriptOutput::None;
        break;
    }
    return info;
}

std::vector<ScriptInfo> list_scripts() {
    std::map<std::string, std::string> by_name;
    std::vector<std::string> dirs = data_dirs("scripts");
    for (const auto &d : dirs) {
        std::error_code ec;
        for (const auto &e : fs::directory_iterator(d, ec)) {
            std::string name = e.path().filename().string();
            if (name.empty() || name[0] == '.' || name.back() == '~')
                continue;
            if (!e.is_regular_file(ec))
                continue;
            by_name[name] = e.path().string();
        }
    }
    std::vector<ScriptInfo> out;
    for (const auto &[name, path] : by_name)
        out.push_back(script_info(path));
    std::sort(out.begin(), out.end(),
              [](const ScriptInfo &a, const ScriptInfo &b) { return a.title < b.title; });
    return out;
}

std::string script_environment(Document &doc, int line, int column, bool selection) {
    std::string env = "env";
    auto add = [&](const char *k, const std::string &v) {
        env += " ";
        env += k;
        env += "=";
        env += shell_quote(v);
    };
    add("GLIMMER_FILE", doc.path());
    add("GLIMMER_LANGUAGE", doc.language() ? doc.language()->id : "");
    add("GLIMMER_LINE", std::to_string(line));
    add("GLIMMER_COLUMN", std::to_string(column));
    add("GLIMMER_SELECTION", selection ? "1" : "0");
    add("GLIMMER_TAB_WIDTH", std::to_string(doc.buffer()->tab_distance()));
    add("PYTHONIOENCODING", "utf-8");
    return env;
}

}  // namespace glimmer
