// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Printing a document with its syntax colors.
#pragma once

#include <string>

namespace glimmer {

class Document;
struct Settings;

// Shows the print dialog and prints. Returns false on error (error set) or
// when cancelled (error empty).
bool print_document(Document &doc, const Settings &settings, std::string &error);

}  // namespace glimmer
