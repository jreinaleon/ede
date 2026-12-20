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
