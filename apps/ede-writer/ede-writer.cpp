// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Writer: documents in Markdown with a preview. The window of ede-editor-core, the preview
// beside it (ede::edemark of ede-office-core) and the menus to write Markdown.

#include <edelib/Handle.h>
#include <edelib/Nls.h>
#include <config.h>

#include "Ask.h"
#include "PadWindow.h"
#include "format.h"
#include "preview.h"

#include <FL/Fl.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Tile.H>
#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {

constexpr double kDelay = 0.4;      // seconds without a key before the preview is made
constexpr int kMinPane = 200;
constexpr int kWidth = 1000, kHeight = 640;

// A tile that says where its bar was left.
class SplitTile : public Fl_Tile {
public:
  using Fl_Tile::Fl_Tile;
  std::function<void()> on_split;
  int handle(int event) override {
    int used = Fl_Tile::handle(event);
    if (used && event == FL_RELEASE && on_split) on_split();
    return used;
  }
};

class WriterWindow : public glimmer::PadWindow {
public:
  WriterWindow()
      : glimmer::PadWindow(kWidth, kHeight,
                           {"Writer",
                            std::string(EDE_PROGRAM_VERSION) + "\n" +
                                _("Documents in Markdown with a preview."),
                            ".md", "Markdown\t*.{md,markdown}", true}) {
    begin();
    tile_ = new SplitTile(0, 0, kWidth, kHeight);
    tile_->end();
    end();
    tile_->add(editor());
    preview_ = new Preview(kWidth / 2, 0, kWidth - kWidth / 2, kHeight);
    tile_->add(preview_);
    tile_->on_split = [this] {
      if (tile_->w() > 0) split_ = double(editor().w()) / tile_->w();
      schedule(false);
    };
    resizable(tile_);
    size_range(2 * kMinPane, 240);
  }

  ~WriterWindow() override { Fl::remove_timeout(render_cb, this); }

protected:
  void add_menus() override {
    add_command(_("&View/&Preview"), FL_F + 9, [this] {
      show_preview_ = toggle_state();
      layout();
      redraw();
      schedule(false);
    }, FL_MENU_TOGGLE | FL_MENU_VALUE);
    add_command(_("&View/Re&fresh Preview"), FL_F + 5, [this] { render(); });
    add_command(_("&Insert/&Table from CSV..."), 0, [this] { insert_file("", false); });
    add_command(_("&Insert/&Bar Chart from CSV..."), 0, [this] { insert_file("bar", false); });
    add_command(_("&Insert/&Line Chart from CSV..."), 0, [this] { insert_file("line", false); });
    add_command(_("&Insert/&Picture..."), 0, [this] { insert_file("", true); });
    add_command(_("F&ormat/&Bold"), FL_CTRL + 'b', [this] { emphasis("**"); });
    add_command(_("F&ormat/&Italic"), FL_CTRL + 'i', [this] { emphasis("*"); },
                FL_MENU_DIVIDER);
    add_command(_("F&ormat/Heading &1"), FL_CTRL + '1', [this] { heading(1); });
    add_command(_("F&ormat/Heading &2"), FL_CTRL + '2', [this] { heading(2); });
    add_command(_("F&ormat/Heading &3"), FL_CTRL + '3', [this] { heading(3); },
                FL_MENU_DIVIDER);
    add_command(_("F&ormat/Bulleted &List"), 0,
                [this] { change_lines([](const std::string &s) { return writer::toggle_list(s); }); });
  }

  void place_content(int x, int y, int w, int h) override {
    tile_->resize(x, y, w, h);
    int left = w;
    if (show_preview_) {
      left = std::clamp(int(w * split_), std::min(kMinPane, w / 2),
                        std::max(w - kMinPane, w / 2));
      preview_->show();
    } else {
      preview_->hide();
    }
    editor().resize(x, y, left, h);
    preview_->resize(x + left, y, w - left, h);
    tile_->init_sizes();
    if (preview_->chart_width() != chart_width_) schedule(false);
  }

  void text_changed() override { schedule(false); }

  void document_changed() override {
    bool other = document().path() != path_;
    path_ = document().path();
    schedule(other);
  }

private:
  SplitTile *tile_ = nullptr;
  Preview *preview_ = nullptr;
  bool show_preview_ = true;
  double split_ = 0.5;
  std::string path_;
  bool new_document_ = true;
  int chart_width_ = 0;

  void schedule(bool new_document) {
    new_document_ = new_document_ || new_document;
    Fl::remove_timeout(render_cb, this);
    Fl::add_timeout(kDelay, render_cb, this);
  }

  static void render_cb(void *self) { static_cast<WriterWindow *>(self)->render(); }

  std::string folder() {
    return document().path().empty() ? std::string()
                                     : fs::path(document().path()).parent_path().string();
  }

  void render() {
    Fl::remove_timeout(render_cb, this);
    if (!show_preview_) return;
    Fl_Text_Buffer *b = document().buffer();
    const edelib::MallocPtr<char> owned(b->text());
    const char *text = owned.get();
    // at the end of the text the preview goes on with the writing
    int pos = editor().insert_position();
    bool follow = !new_document_ && b->length() > 0 && b->count_lines(pos, b->length()) < 2;
    chart_width_ = preview_->chart_width();
    preview_->show_markdown(text, folder(), follow, new_document_);
    new_document_ = false;
      }

  // Puts text in place of [start, end) and leaves [from, to) of it selected.
  void replace(int start, int end, const std::string &text, int from, int to) {
    Fl_Text_Buffer *b = document().buffer();
    b->replace(start, end, text.c_str());
    if (from < to) b->select(start + from, start + to);
    else b->unselect();
    editor().insert_position(start + to);
    editor().show_insert_position();
    editor().update_cursor_state(true);
    editor().take_focus();
  }

  std::string range(int start, int end) {
    const edelib::MallocPtr<char> t(document().buffer()->text_range(start, end));
    return t.get();
  }

  void emphasis(const std::string &mark) {
    int start, end;
    Fl_Text_Buffer *b = document().buffer();
    if (!b->selection_position(&start, &end)) start = end = editor().insert_position();
    std::string out = writer::toggle_emphasis(range(start, end), mark);
    int size = (int)out.size();
    if (start == end) replace(start, end, out, size / 2, size / 2);
    else replace(start, end, out, 0, size);
  }

  template <typename F>
  void change_lines(F change) {
    Fl_Text_Buffer *b = document().buffer();
    int start, end;
    bool selected = b->selection_position(&start, &end);
    if (!selected) start = end = editor().insert_position();
    // a selection that ends at the start of a line does not include that line
    if (end > start && b->byte_at(end - 1) == '\n') end--;
    start = b->line_start(start);
    end = b->line_end(end);
    std::string out = change(range(start, end));
    int size = (int)out.size();
    replace(start, end, out, selected ? 0 : size, size);
  }

  void heading(int level) {
    change_lines([level](const std::string &s) { return writer::toggle_heading(s, level); });
  }

  // Tables, charts and pictures are files of the folder of the document.
  void insert_file(const std::string &mode, bool picture) {
    if (document().path().empty()) {
      if (glimmer::ask_choice(_("The files must be in the folder of the document.\nSave the "
                                "document first?"),
                              _("Cancel"), _("Save"), nullptr) != 1 ||
          !save())
        return;
    }
    Fl_Native_File_Chooser fc;
    fc.title(picture ? _("Insert Picture") : _("Insert CSV File"));
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    std::string filter = picture ? std::string(_("Pictures")) + "\t*.{png,jpg,jpeg,gif}"
                                 : std::string(_("CSV files")) + "\t*.csv";
    fc.filter(filter.c_str());
    std::string dir = folder();
    fc.directory(dir.c_str());
    if (fc.show() != 0) return;
    fs::path file = fc.filename();
    std::error_code ec;
    if (!fs::equivalent(file.parent_path(), dir, ec) || fs::is_symlink(file, ec)) {
      glimmer::ask_alert(_("\"%s\" is not in the folder of the document:\n%s\nCopy it there "
                           "first."),
                         file.filename().c_str(), dir.c_str());
      return;
    }
    Fl_Text_Buffer *b = document().buffer();
    int pos = editor().insert_position();
    std::string before = range(std::max(0, pos - 2), pos);
    std::string after = range(pos, std::min(b->length(), pos + 2));
    std::string out = writer::as_paragraph(
        before, writer::file_link(file.filename().string(), mode, picture), after);
    replace(pos, pos, out, (int)out.size(), (int)out.size());
  }
};

void print_help() {
  puts(_("Usage: ede-writer [FILE]"));
  puts(_("Writer of EDE: documents in Markdown with a preview."));
}

} // namespace

int main(int argc, char **argv) {
  EDE_APPLICATION("ede-writer");

  const char *file = nullptr;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
      print_help();
      return 0;
    }
    if ((argv[i][0] == '-' && argv[i][1]) || file) {
      fprintf(stderr, _("ede-writer: unexpected argument %s\n"), argv[i]);
      return 2;
    }
    file = argv[i];
  }

  Fl::lock();  // the preview is made in another thread
  fl_register_images();
  int ret;
  {
    WriterWindow win;
    win.build();
    glimmer::set_dialog_window([&win]() -> Fl_Window * { return &win; });
    win.show();
    if (file) win.open_file(file);
    ret = Fl::run();
    glimmer::set_dialog_window(nullptr);
  }
  return ret;
}
