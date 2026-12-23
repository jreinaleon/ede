// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Document.h"

#include <FL/Fl.H>
#include <FL/Fl_Text_Buffer.H>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace glimmer {

namespace {

int count_newlines(const char *s, int n) {
    int c = 0;
    for (int i = 0; i < n; i++)
        if (s[i] == '\n')
            c++;
    return c;
}

}  // namespace

Document::Document() {
    text_ = std::make_unique<Fl_Text_Buffer>();
    style_ = std::make_unique<Fl_Text_Buffer>();
    // Keep the transcoding warning of FLTK quiet: files are decoded here.
    text_->transcoding_warning_action = nullptr;
    hl_ = std::make_unique<Highlighter>(text_.get(), style_.get());
    hl_->line_overlay = [this](int line) {
        if (bookmarks_.count(line))
            return Overlay::Bookmark;
        if (highlight_current_ && line == current_line_)
            return Overlay::CurrentLine;
        return Overlay::None;
    };
    hl_->on_restyle = [this](int a, int b) {
        if (on_restyle)
            on_restyle(a, b);
    };
    text_->add_modify_callback(modify_cb, this);
}

Document::~Document() {
    Fl::remove_timeout(highlight_timeout, this);
    text_->remove_modify_callback(modify_cb, this);
    hl_.reset(); // before the buffers it works on
}

void Document::set_title(const std::string &t) {
    title_ = t;
    if (on_status_change)
        on_status_change();
}

std::string Document::display_name() const {
    if (!title_.empty() && path_.empty())
        return title_;
    if (!path_.empty())
        return fs::path(path_).filename().string();
    return _("Untitled ") + std::to_string(untitled_ > 0 ? untitled_ : 1);
}

void Document::set_modified(bool m) {
    if (m == modified_)
        return;
    modified_ = m;
    if (on_status_change)
        on_status_change();
}

void Document::modify_cb(int pos, int inserted, int deleted, int, const char *deleted_text,
                         void *data) {
    auto *d = static_cast<Document *>(data);
    if (inserted == 0 && deleted == 0)
        return;
    // Fl_Text_Buffer::tab_distance() reports the whole text as replaced by
    // itself; that is not an edit.
    if (inserted == deleted && deleted_text && pos == 0 && inserted == d->text_->length()) {
        const std::unique_ptr<char, void (*)(void *)> now(d->text_->text_range(0, inserted), std::free);
        bool same = std::memcmp(now.get(), deleted_text, size_t(inserted)) == 0;
        if (same)
            return;  // styles, bookmarks and the modified flag stay valid
    }
    d->hl_->text_modified(pos, inserted, deleted, deleted_text);
    if (!d->bookmarks_.empty()) {
        int line = d->text_->count_lines(0, pos);
        int removed = deleted_text ? count_newlines(deleted_text, deleted) : 0;
        int added = 0;
        if (inserted > 0) {
            const std::unique_ptr<char, void (*)(void *)> t(d->text_->text_range(pos, pos + inserted), std::free);
            added = count_newlines(t.get(), inserted);
        }
        d->shift_bookmarks(line, added, removed);
    }
    if (!d->loading_) {
        d->set_modified(true);
        if (d->on_text_change)
            d->on_text_change(pos, inserted, deleted);
    }
    d->schedule_highlight();
}

void Document::shift_bookmarks(int line, int added, int removed) {
    if (added == removed)
        return;
    std::set<int> out;
    for (int b : bookmarks_) {
        if (b <= line) {
            out.insert(b);
        } else if (b <= line + removed) {
            out.insert(line);  // its line was joined into the edited one
        } else {
            out.insert(b - removed + added);
        }
    }
    bookmarks_ = std::move(out);
}

namespace {

// Highlight for at most ms milliseconds; returns true if work remains.
bool highlight_for(Highlighter &h, double ms) {
    auto start = std::chrono::steady_clock::now();
    while (h.run(64)) {
        std::chrono::duration<double, std::milli> el = std::chrono::steady_clock::now() - start;
        if (el.count() >= ms)
            return true;
    }
    return false;
}

}  // namespace

void Document::schedule_highlight() {
    if (scheduled_ || !hl_->pending())
        return;
    // The edited lines right away, the rest in the background so typing
    // never waits for a big file.
    if (highlight_for(*hl_, 8.0)) {
        scheduled_ = true;
        Fl::add_timeout(0.0, highlight_timeout, this);
    }
}

void Document::highlight_timeout(void *data) {
    auto *d = static_cast<Document *>(data);
    d->scheduled_ = false;
    if (highlight_for(*d->hl_, 25.0)) {
        d->scheduled_ = true;
        Fl::repeat_timeout(0.0, highlight_timeout, data);
    }
}

void Document::remember_disk_state() {
    struct stat st {};
    if (!path_.empty() && ::stat(path_.c_str(), &st) == 0) {
        disk_mtime_ = st.st_mtime;
        disk_size_ = st.st_size;
    } else {
        disk_mtime_ = 0;
        disk_size_ = -1;
    }
}

bool Document::changed_on_disk() const {
    if (path_.empty() || disk_size_ < 0)
        return false;
    struct stat st {};
    if (::stat(path_.c_str(), &st) != 0)
        return false;  // deleted: nothing to reload
    return st.st_mtime != disk_mtime_ || st.st_size != disk_size_;
}

void Document::forget_disk_change() { remember_disk_state(); }

void Document::set_new_path(const std::string &path) {
    path_ = path;
    disk_size_ = -1;
    if (on_status_change)
        on_status_change();
}

void Document::clear() {
    loading_ = true;
    text_->text("");  // also clears the undo history
    loading_ = false;
    info_ = FileText{};
    path_.clear();
    title_.clear();
    bookmarks_.clear();
    remember_disk_state();
    modified_ = false;
    if (on_status_change)
        on_status_change();
}

bool Document::load(const std::string &path, std::string &error) {
    std::string bytes;
    if (!read_file(path, bytes, error))
        return false;
    info_ = decode_file(bytes);
    loading_ = true;
    text_->text(info_.text.c_str());
    loading_ = false;
    info_.text.clear();  // the buffer holds the text now (text() also
                         // clears the undo history)
    path_ = path;
    bookmarks_.clear();
    remember_disk_state();
    modified_ = false;
    if (on_status_change)
        on_status_change();
    schedule_highlight();
    return true;
}

bool Document::save(const std::string &path, std::string &error, int &lost) {
    std::string target = path.empty() ? path_ : path;
    if (target.empty()) {
        error = _("no file name");
        return false;
    }
    const std::unique_ptr<char, void (*)(void *)> t(text_->text(), std::free);
    info_.text = t.get();
    std::string bytes = encode_file(info_, lost);
    info_.text.clear();
    if (!write_file(target, bytes, error))
        return false;
    path_ = target;
    remember_disk_state();
    modified_ = false;
    if (on_status_change)
        on_status_change();
    return true;
}

bool Document::revert(std::string &error) {
    if (path_.empty()) {
        error = _("the document has never been saved");
        return false;
    }
    std::set<int> keep = bookmarks_;
    std::string p = path_;
    if (!load(p, error))
        return false;
    bookmarks_ = keep;
    hl_->rehighlight();
    schedule_highlight();
    return true;
}

void Document::set_language(const LanguageDef *lang, bool explicit_choice) {
    lang_ = lang;
    lang_explicit_ = explicit_choice;
    hl_->set_language(lang);
    schedule_highlight();
}

void Document::toggle_bookmark(int line) {
    if (!bookmarks_.erase(line))
        bookmarks_.insert(line);
    hl_->refresh_overlay(line);
}

void Document::clear_bookmarks() {
    std::set<int> old = bookmarks_;
    bookmarks_.clear();
    for (int l : old)
        hl_->refresh_overlay(l);
}

void Document::set_current_line(int line) {
    if (line == current_line_)
        return;
    int old = current_line_;
    current_line_ = line;
    if (old >= 0)
        hl_->refresh_overlay(old);
    if (line >= 0)
        hl_->refresh_overlay(line);
}

void Document::set_highlight_current_line(bool on) {
    if (on == highlight_current_)
        return;
    highlight_current_ = on;
    if (current_line_ >= 0)
        hl_->refresh_overlay(current_line_);
}

}  // namespace glimmer
