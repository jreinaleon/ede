// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Reading and writing text files: encoding and line endings.
//
// The editor works with UTF-8 and "\n". Files that are not valid UTF-8 are
// read as Windows-1252 (a superset of ISO-8859-1 for printable text) and
// written back in that encoding, so old Latin-1 sources survive a round
// trip unchanged.
#pragma once

#include <string>

namespace glimmer {

struct FileText {
    std::string text;            // UTF-8 with "\n" line endings
    std::string encoding = "UTF-8";  // "UTF-8" or "WINDOWS-1252"
    std::string eol = "lf";      // "lf", "crlf" or "cr"
    bool bom = false;            // UTF-8 byte order mark present
    bool had_nul = false;        // NUL bytes were replaced (binary file?)
};

bool is_valid_utf8(const std::string &s);
std::string cp1252_to_utf8(const std::string &s);
// Characters that cannot be represented become '?'; lost counts them.
std::string utf8_to_cp1252(const std::string &s, int &lost);

// Decode raw file bytes.
FileText decode_file(const std::string &bytes);
// Encode for writing; lost counts characters that could not be encoded.
std::string encode_file(const FileText &ft, int &lost);

bool read_file(const std::string &path, std::string &bytes, std::string &error);
// Writes through a temporary file in the same directory and renames it,
// keeping the permissions of an existing file.
bool write_file(const std::string &path, const std::string &bytes, std::string &error);

}  // namespace glimmer
