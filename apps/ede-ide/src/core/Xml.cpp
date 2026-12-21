// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Xml.h"

#include <cstdint>
#include <fstream>
#include <sstream>

namespace glimmer {

const XmlNode *XmlNode::child(const std::string &child_name) const {
    for (const auto &c : children)
        if (c->name == child_name)
            return c.get();
    return nullptr;
}

std::vector<const XmlNode *> XmlNode::children_named(const std::string &child_name) const {
    std::vector<const XmlNode *> out;
    for (const auto &c : children)
        if (c->name == child_name)
            out.push_back(c.get());
    return out;
}

std::string XmlNode::child_text(const std::string &child_name,
                                const std::string &fallback) const {
    const XmlNode *c = child(child_name);
    return c ? c->text : fallback;
}

const std::string *XmlNode::attribute(const std::string &attr_name) const {
    for (const auto &a : attributes)
        if (a.first == attr_name)
            return &a.second;
    return nullptr;
}

namespace {

void append_utf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x110000) {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

class Parser {
public:
    explicit Parser(const std::string &d) : data_(d) {}

    std::unique_ptr<XmlNode> parse_document(std::string *error) {
        try {
            skip_misc();
            if (!peek_is("<"))
                fail(_("expected the root element"));
            auto root = parse_element();
            // Anything after the first root element is ignored on purpose.
            return root;
        } catch (const std::string &msg) {
            if (error)
                *error = msg;
            return nullptr;
        }
    }

private:
    const std::string &data_;
    size_t pos_ = 0;

    [[noreturn]] void fail(const std::string &msg) const {
        int line = 1;
        for (size_t i = 0; i < pos_ && i < data_.size(); i++)
            if (data_[i] == '\n')
                line++;
        throw _("line ") + std::to_string(line) + ": " + msg;
    }

    bool at_end() const { return pos_ >= data_.size(); }
    bool peek_is(const char *s) const { return data_.compare(pos_, std::char_traits<char>::length(s), s) == 0; }

    void skip_spaces() {
        while (!at_end() && (data_[pos_] == ' ' || data_[pos_] == '\t' ||
                             data_[pos_] == '\n' || data_[pos_] == '\r'))
            pos_++;
    }

    void skip_until(const char *end) {
        size_t p = data_.find(end, pos_);
        if (p == std::string::npos)
            fail(std::string(_("missing ")) + end);
        pos_ = p + std::char_traits<char>::length(end);
    }

    // Whitespace, comments, processing instructions and DOCTYPE.
    void skip_misc() {
        for (;;) {
            skip_spaces();
            if (peek_is("<?"))
                skip_until("?>");
            else if (peek_is("<!--"))
                skip_until("-->");
            else if (peek_is("<!DOCTYPE"))
                skip_until(">");
            else
                return;
        }
    }

    static bool is_name_char(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' ||
               c == ':' || (unsigned char)c >= 0x80;
    }

    std::string parse_name() {
        size_t start = pos_;
        while (!at_end() && is_name_char(data_[pos_]))
            pos_++;
        if (start == pos_)
            fail(_("expected a name"));
        return data_.substr(start, pos_ - start);
    }

    // Decode one entity starting at '&'.
    void parse_entity(std::string &out) {
        size_t semi = data_.find(';', pos_);
        if (semi == std::string::npos || semi - pos_ > 12) {
            // Not an entity: keep the ampersand literally (lenient).
            out += '&';
            pos_++;
            return;
        }
        std::string ent = data_.substr(pos_ + 1, semi - pos_ - 1);
        if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "amp") out += '&';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (!ent.empty() && ent[0] == '#') {
            uint32_t cp = 0;
            try {
                if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X'))
                    cp = std::stoul(ent.substr(2), nullptr, 16);
                else
                    cp = std::stoul(ent.substr(1), nullptr, 10);
            } catch (...) {
                fail(_("bad character reference &") + ent + ";");
            }
            append_utf8(out, cp);
        } else {
            out += '&';
            pos_++;
            return;
        }
        pos_ = semi + 1;
    }

    std::string parse_attribute_value() {
        if (at_end() || (data_[pos_] != '"' && data_[pos_] != '\''))
            fail(_("expected a quoted attribute value"));
        char q = data_[pos_++];
        std::string out;
        while (!at_end() && data_[pos_] != q) {
            if (data_[pos_] == '&')
                parse_entity(out);
            else
                out += data_[pos_++];
        }
        if (at_end())
            fail(_("unterminated attribute value"));
        pos_++;
        return out;
    }

    std::unique_ptr<XmlNode> parse_element() {
        pos_++;  // '<'
        auto node = std::make_unique<XmlNode>();
        node->name = parse_name();
        for (;;) {
            skip_spaces();
            if (at_end())
                fail(_("unterminated tag <") + node->name + ">");
            if (peek_is("/>")) {
                pos_ += 2;
                return node;
            }
            if (data_[pos_] == '>') {
                pos_++;
                break;
            }
            std::string an = parse_name();
            skip_spaces();
            if (at_end() || data_[pos_] != '=')
                fail(_("expected '=' after attribute ") + an);
            pos_++;
            skip_spaces();
            node->attributes.emplace_back(an, parse_attribute_value());
        }
        // Content.
        for (;;) {
            if (at_end())
                fail(_("missing </") + node->name + ">");
            char c = data_[pos_];
            if (c == '<') {
                if (peek_is("</")) {
                    pos_ += 2;
                    std::string end = parse_name();
                    if (end != node->name)
                        fail(_("expected </") + node->name + _("> but found </") + end + ">");
                    skip_spaces();
                    if (at_end() || data_[pos_] != '>')
                        fail(_("expected '>'"));
                    pos_++;
                    return node;
                } else if (peek_is("<!--")) {
                    skip_until("-->");
                } else if (peek_is("<![CDATA[")) {
                    size_t start = pos_ + 9;
                    size_t e = data_.find("]]>", start);
                    if (e == std::string::npos)
                        fail(_("unterminated CDATA"));
                    node->text.append(data_, start, e - start);
                    pos_ = e + 3;
                } else if (peek_is("<?")) {
                    skip_until("?>");
                } else {
                    node->children.push_back(parse_element());
                }
            } else if (c == '&') {
                parse_entity(node->text);
            } else {
                node->text += c;
                pos_++;
            }
        }
    }
};

}  // namespace

std::unique_ptr<XmlNode> xml_parse(const std::string &data, std::string *error) {
    Parser p(data);
    return p.parse_document(error);
}

std::unique_ptr<XmlNode> xml_parse_file(const std::string &path, std::string *error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error)
            *error = _("cannot open ") + path;
        return nullptr;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return xml_parse(ss.str(), error);
}

}  // namespace glimmer
