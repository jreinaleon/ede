// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// An open file: text, styles, highlighting and per-document settings.
#pragma once

#include "FileText.h"
#include "Highlighter.h"
#include "Language.h"
#include "TextOps.h"

#include <ctime>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>

class Fl_Text_Buffer;

namespace glimmer {

class Document {
public:
    Document();
    ~Document();

    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;

    Fl_Text_Buffer *buffer() const { return text_.get(); }
    Fl_Text_Buffer *style_buffer() const { return style_.get(); }
    Highlighter &highlighter() { return *hl_; }

    // File name, empty for a new document.
    const std::string &path() const { return path_; }
    std::string display_name() const;  // title, file name or "Untitled N"
    // A name for documents that are not files (e.g. "man printf").
    void set_title(const std::string &t);
    int untitled_number() const { return untitled_; }
    void set_untitled_number(int n) { untitled_ = n; }

    bool modified() const { return modified_; }
    void set_modified(bool m);

    // Name a document whose file does not exist yet.
    void set_new_path(const std::string &path);
    // Back to a new, empty document (no name, UTF-8, no undo).
    void clear();
    // Load a file into the document. Returns false and sets error.
    bool load(const std::string &path, std::string &error);
    // Save to path (the current one if empty). lost receives the number of
    // characters the encoding could not represent.
    bool save(const std::string &path, std::string &error, int &lost);
    // Reload from disk, keeping the cursor line.
    bool revert(std::string &error);
    // True if the file changed on disk since it was loaded or saved.
    bool changed_on_disk() const;
    void forget_disk_change();  // the user chose to keep this version

    // Encoding and line endings used when saving.
    FileText &file_info() { return info_; }

    // Language; the explicit choice wins over detection by file name.
    const LanguageDef *language() const { return lang_; }
    void set_language(const LanguageDef *lang, bool explicit_choice);
    bool language_explicit() const { return lang_explicit_; }

    // Per-document overrides of the preferences (unset: use language,
    // then preferences).
    std::optional<int> tab_width;
    std::optional<bool> use_spaces;
    std::optional<bool> auto_indent;

    // Bookmarked lines (0-based). Kept in step with edits.
    const std::set<int> &bookmarks() const { return bookmarks_; }
    void toggle_bookmark(int line);
    void clear_bookmarks();

    // Line of the cursor, for the current line overlay (-1: none).
    void set_current_line(int line);
    int current_line() const { return current_line_; }
    void set_highlight_current_line(bool on);

    // Called when modified() changes and when the file name changes.
    std::function<void()> on_status_change;
    // Styles of [start, end) changed and must be redrawn.
    std::function<void(int, int)> on_restyle;
    // Called after the text changed (pos, inserted, deleted).
    std::function<void(int, int, int)> on_text_change;

    // Highlighting runs in slices from an FLTK timeout.
    void schedule_highlight();

private:
    std::unique_ptr<Fl_Text_Buffer> text_;
    std::unique_ptr<Fl_Text_Buffer> style_;
    std::unique_ptr<Highlighter> hl_;
    std::string path_;
    std::string title_;
    int untitled_ = 0;
    bool modified_ = false;
    bool loading_ = false;
    FileText info_;
    const LanguageDef *lang_ = nullptr;
    bool lang_explicit_ = false;
    std::set<int> bookmarks_;
    int current_line_ = -1;
    bool highlight_current_ = true;
    time_t disk_mtime_ = 0;
    long long disk_size_ = -1;
    bool scheduled_ = false;

    void remember_disk_state();
    static void modify_cb(int pos, int inserted, int deleted, int restyled,
                          const char *deleted_text, void *data);
    static void highlight_timeout(void *data);
    void shift_bookmarks(int line, int added, int removed);
};

}  // namespace glimmer
