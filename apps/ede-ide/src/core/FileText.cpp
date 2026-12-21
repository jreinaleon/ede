// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "FileText.h"

#include "TextOps.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace glimmer {

namespace {

// Windows-1252 bytes 0x80..0x9F; 0 marks unused positions.
constexpr uint16_t kCp1252High[32] = {
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178,
};

void put_utf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Decode one UTF-8 sequence at s[i]; returns its length or 0 if invalid.
int utf8_decode(const std::string &s, size_t i, uint32_t &cp) {
    unsigned char c = (unsigned char)s[i];
    int len;
    if (c < 0x80) {
        cp = c;
        return 1;
    } else if ((c & 0xE0) == 0xC0) {
        cp = c & 0x1F;
        len = 2;
    } else if ((c & 0xF0) == 0xE0) {
        cp = c & 0x0F;
        len = 3;
    } else if ((c & 0xF8) == 0xF0) {
        cp = c & 0x07;
        len = 4;
    } else {
        return 0;
    }
    if (i + len > s.size())
        return 0;
    for (int k = 1; k < len; k++) {
        unsigned char cc = (unsigned char)s[i + k];
        if ((cc & 0xC0) != 0x80)
            return 0;
        cp = (cp << 6) | (cc & 0x3F);
    }
    // Overlong forms, surrogates and out of range values are invalid.
    if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) ||
        (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        return 0;
    return len;
}

}  // namespace

bool is_valid_utf8(const std::string &s) {
    size_t i = 0;
    uint32_t cp;
    while (i < s.size()) {
        int n = utf8_decode(s, i, cp);
        if (n == 0)
            return false;
        i += n;
    }
    return true;
}

std::string cp1252_to_utf8(const std::string &s) {
    std::string out;
    out.reserve(s.size() + s.size() / 8);
    for (unsigned char c : s) {
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0xA0) {
            uint16_t cp = kCp1252High[c - 0x80];
            put_utf8(out, cp ? cp : c);
        } else {
            put_utf8(out, c);
        }
    }
    return out;
}

std::string utf8_to_cp1252(const std::string &s, int &lost) {
    lost = 0;
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp;
        int n = utf8_decode(s, i, cp);
        if (n == 0) {
            out += '?';
            lost++;
            i++;
            continue;
        }
        i += n;
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) {
            out += char(cp);
            continue;
        }
        int found = -1;
        for (int k = 0; k < 32; k++)
            if (kCp1252High[k] == cp)
                found = k;
        if (found >= 0) {
            out += char(0x80 + found);
        } else if (cp >= 0x80 && cp < 0xA0) {
            out += char(cp);
        } else {
            out += '?';
            lost++;
        }
    }
    return out;
}

FileText decode_file(const std::string &bytes) {
    FileText ft;
    std::string data = bytes;
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF &&
        (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF) {
        ft.bom = true;
        data.erase(0, 3);
    }
    if (data.find('\0') != std::string::npos) {
        // Fl_Text_Buffer cannot hold NUL bytes.
        ft.had_nul = true;
        for (auto &c : data)
            if (c == '\0')
                c = ' ';
    }
    if (is_valid_utf8(data)) {
        ft.encoding = "UTF-8";
    } else {
        ft.encoding = "WINDOWS-1252";
        data = cp1252_to_utf8(data);
    }
    ft.eol = detect_eol(data);
    ft.text = ft.eol == "lf" ? std::move(data) : convert_eol(data, "lf");
    return ft;
}

std::string encode_file(const FileText &ft, int &lost) {
    lost = 0;
    std::string data = ft.eol == "lf" ? ft.text : convert_eol(ft.text, ft.eol);
    if (ft.encoding == "WINDOWS-1252")
        data = utf8_to_cp1252(data, lost);
    else if (ft.bom)
        data.insert(0, "\xEF\xBB\xBF");
    return data;
}

bool read_file(const std::string &path, std::string &bytes, std::string &error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = std::strerror(errno);
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    if (f.bad()) {
        error = _("read error");
        return false;
    }
    bytes = ss.str();
    return true;
}

bool write_file(const std::string &path, const std::string &bytes, std::string &error) {
    struct stat st {};
    bool exists = ::stat(path.c_str(), &st) == 0;
    // A symbolic link is written through: replacing it would break it.
    struct stat lst {};
    bool is_link = ::lstat(path.c_str(), &lst) == 0 && S_ISLNK(lst.st_mode);

    if (is_link) {
        std::FILE *f = std::fopen(path.c_str(), "wb");
        if (!f) {
            error = std::strerror(errno);
            return false;
        }
        bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        ok = (std::fclose(f) == 0) && ok;
        if (!ok)
            error = std::strerror(errno);
        return ok;
    }

    std::string tmp = path + ".ede-ide-tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
        // The directory may not be writable while the file is: write in place.
        f = std::fopen(path.c_str(), "wb");
        if (!f) {
            error = std::strerror(errno);
            return false;
        }
        bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        ok = (std::fclose(f) == 0) && ok;
        if (!ok)
            error = std::strerror(errno);
        return ok;
    }
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = (std::fflush(f) == 0) && ok;
    ok = (::fsync(fileno(f)) == 0) && ok;
    ok = (std::fclose(f) == 0) && ok;
    if (!ok) {
        error = std::strerror(errno);
        std::remove(tmp.c_str());
        return false;
    }
    if (exists)
        ::chmod(tmp.c_str(), st.st_mode & 07777);
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        error = std::strerror(errno);
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

}  // namespace glimmer
