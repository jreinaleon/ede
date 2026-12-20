// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Minimal XML reader, enough for Glimmer .lang files.
//
// Supports elements, attributes, text, CDATA, comments, processing
// instructions and the predefined and numeric character entities.
// It does not validate and does not handle DTDs. Only the first root
// element is read: Glimmer .lang files carry a second top-level element
// (<python-definition>) with raw Python code that is not valid XML.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace glimmer {

struct XmlNode {
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::string text;  // concatenated character data of this element
    std::vector<std::unique_ptr<XmlNode>> children;

    // First child with the given name, or nullptr.
    const XmlNode *child(const std::string &child_name) const;
    // All children with the given name.
    std::vector<const XmlNode *> children_named(const std::string &child_name) const;
    // Text of the first child with the given name, or fallback.
    std::string child_text(const std::string &child_name,
                           const std::string &fallback = {}) const;
    const std::string *attribute(const std::string &attr_name) const;
};

// Parse a document; on error returns nullptr and sets error (if not null)
// to a message with the line number.
std::unique_ptr<XmlNode> xml_parse(const std::string &data, std::string *error = nullptr);

// Read and parse a file.
std::unique_ptr<XmlNode> xml_parse_file(const std::string &path, std::string *error = nullptr);

}  // namespace glimmer
