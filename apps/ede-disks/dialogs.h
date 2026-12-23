// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The questions ede-disks asks before doing something.

#ifndef EDE_DISKS_DIALOGS_H
#define EDE_DISKS_DIALOGS_H

#include "ops.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ui {

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text);

// the name of a file system or content type for the user
std::string type_name(const std::string &type);

// false unless the user chose \p action; Enter and Escape are "Cancel"
bool confirm(const std::string &question, const std::string &action);

// what to make: for a new partition also its size, up to \p max_mib (0: no size asked)
struct FormatChoice {
	disks::Format format;
	std::uint64_t mib = 0;
};
std::optional<FormatChoice> ask_format(const char *title, const std::vector<disks::Filesystem> &types,
                                       std::uint64_t max_mib);

std::optional<std::uint64_t> ask_size(const char *title, std::uint64_t mib, std::uint64_t min_mib,
                                      std::uint64_t max_mib);

// "gpt" or "dos"
std::optional<std::string> ask_table();

// the drive's health report, with its self tests
void show_health(disks::Client &client, const std::string &drive, const std::string &name,
                 const std::function<const disks::Smart *()> &smart);

}  // namespace ui
#endif
