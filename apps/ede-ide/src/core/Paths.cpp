// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Paths.h"

#include "ede-ide-config.h"

#include <cstdlib>
#include <filesystem>
#include <pwd.h>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace glimmer {

std::string home_dir() {
    if (const char *h = std::getenv("HOME"); h && *h)
        return h;
    if (const passwd *pw = getpwuid(getuid()))
        return pw->pw_dir;
    return "/";
}

namespace {

std::string env_or(const char *var, const std::string &fallback) {
    const char *v = std::getenv(var);
    // XDG says relative paths are invalid and must be ignored.
    if (v && *v == '/')
        return v;
    return fallback;
}

std::string exe_dir() {
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (ec)
        return {};
    return p.parent_path().string();
}

}  // namespace

std::string config_dir() { return env_or("XDG_CONFIG_HOME", home_dir() + "/.config") + "/ede"; }

std::string config_file() { return config_dir() + "/ede-ide.conf"; }

std::string app_config_dir() { return config_dir() + "/ede-ide"; }

std::string user_data_dir() {
    return env_or("XDG_DATA_HOME", home_dir() + "/.local/share") + "/ede-ide";
}

std::vector<std::string> data_dirs(const std::string &subdir) {
    std::vector<std::string> dirs;
    std::error_code ec;
    auto add = [&](const std::string &d) {
        std::string p = d + "/" + subdir;
        if (!fs::is_directory(p, ec))
            return;
        for (const auto &x : dirs)
            if (fs::equivalent(x, p, ec))
                return;
        dirs.push_back(p);
    };

    // Running from the build tree: use the data of the source tree.
    std::string exe = exe_dir();
    std::string build = EDE_IDE_BUILD_DIR;
    if (!exe.empty() && exe.compare(0, build.size(), build) == 0)
        add(EDE_IDE_SOURCE_DATA_DIR);

    add(EDE_IDE_DATA_DIR);
    // A relocated installation: <prefix>/bin/../share/ede-ide.
    if (!exe.empty())
        add(exe + "/../share/ede-ide");

    // XDG_DATA_DIRS is ordered from the most important; reverse it.
    std::vector<std::string> xdg;
    std::istringstream ss(env_or("XDG_DATA_DIRS", "/usr/local/share:/usr/share"));
    for (std::string d; std::getline(ss, d, ':');)
        if (!d.empty() && d[0] == '/')
            xdg.push_back(d + "/ede-ide");
    for (auto it = xdg.rbegin(); it != xdg.rend(); ++it)
        add(*it);

    add(user_data_dir());
    return dirs;
}

std::string tilde_path(const std::string &path) {
    std::string h = home_dir();
    if (h.size() > 1 && path.compare(0, h.size(), h) == 0 &&
        (path.size() == h.size() || path[h.size()] == '/'))
        return "~" + path.substr(h.size());
    return path;
}

std::string absolute_path(const std::string &path) {
    std::error_code ec;
    fs::path p = fs::absolute(path, ec);
    if (ec)
        return path;
    return p.lexically_normal().string();
}

}  // namespace glimmer
