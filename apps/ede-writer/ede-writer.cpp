// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Writer: documents in Markdown with a preview. The window of ede-editor-core, the preview
// beside it (ede::edemark of ede-office-core) and the menus to write Markdown.

#include <edelib/Handle.h>
#include <edelib/Nls.h>
#include <config.h>

#include "Ask.h"
#include "export.h"
#include "markdown.h"
#include "PadWindow.h"
#include "format.h"
#include "preview.h"

#include <FL/Fl.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Tile.H>
#include <FL/fl_draw.H>
#include <edelib/Child.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>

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

  ~WriterWindow() override {
    Fl::remove_timeout(render_cb, this);
    Fl::remove_timeout(print_cb, this);
    remove_print_file();
  }

protected:
  void add_file_menus() override {
    add_command(_("&File/Export as P&DF..."), 0, [this] { export_document(true); });
    add_command(_("&File/Export as &HTML..."), 0, [this] { export_document(false); });
    add_command(_("&File/&Print..."), FL_CTRL + 'p', [this] { print(); }, FL_MENU_DIVIDER);
  }

  void add_tools() override {
    tool_gap();
    add_tool("document-print", _("Print"), [this] { print(); }, _("Print"));
    add_tool("application-pdf", _("Export as PDF"), [this] { export_document(true); }, "PDF");
    tool_gap();
    add_tool("format-text-bold", _("Bold"), [this] { emphasis("**"); }, "B");
    add_tool("format-text-italic", _("Italic"), [this] { emphasis("*"); }, "I");
    add_tool("format-text-code", _("Code"), [this] { code(); }, "< >");
    add_tool("insert-link", _("Link"), [this] { insert_link(); }, _("Link"));
    tool_gap();
    add_tool("format-text-heading", _("Heading"), [this] { heading(2); }, "H");
    add_tool("format-list-unordered", _("Bulleted List"),
             [this] { change_lines([](const std::string &s) { return writer::toggle_list(s); }); },
             "•");
    add_tool("format-list-ordered", _("Numbered List"), [this] {
      change_lines([](const std::string &s) { return writer::toggle_numbered(s); });
    }, "1.");
    add_tool("format-text-blockquote", _("Quote"), [this] {
      change_lines([](const std::string &s) { return writer::toggle_quote(s); });
    }, "“ ”");
    tool_gap();
    add_tool("insert-table", _("Table from CSV"), [this] { insert_file("", false); }, _("Table"));
    add_tool("office-chart-bar", _("Bar Chart from CSV"), [this] { insert_file("bar", false); },
             _("Chart"));
    add_tool("insert-image", _("Picture"), [this] { insert_file("", true); }, _("Picture"));
  }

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
    add_command(_("F&ormat/N&umbered List"), 0, [this] {
      change_lines([](const std::string &s) { return writer::toggle_numbered(s); });
    });
    add_command(_("F&ormat/&Quote"), 0, [this] {
      change_lines([](const std::string &s) { return writer::toggle_quote(s); });
    });
    add_command(_("F&ormat/Code"), 0, [this] { code(); });
    add_command(_("&Insert/Li&nk..."), FL_CTRL + 'k', [this] { insert_link(); });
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

  edelib::Child print_job_;
  std::string print_file_;

  // The document as HTML for a file or the printer, with its charts in a folder of their own.
  // Waits for gnuplot.
  template <typename F>
  bool with_html(F use) {
    const char *tmp = std::getenv("XDG_RUNTIME_DIR");
    std::string charts = std::string(tmp && *tmp ? tmp : "/tmp") + "/ede-writer-XXXXXX";
    ede::MarkdownOptions options;
    options.document_dir = folder().empty() ? "/dev/null" : folder();
    if (mkdtemp(charts.data())) options.chart_dir = charts;
    fl_cursor(FL_CURSOR_WAIT);
    Fl::check();
    const edelib::MallocPtr<char> text(document().buffer()->text());
    const bool ok = use(ede::markdown_to_html(text.get(), options));
    std::error_code ec;
    if (!options.chart_dir.empty()) fs::remove_all(options.chart_dir, ec);
    fl_cursor(FL_CURSOR_DEFAULT);
    return ok;
  }

  std::string name_without_extension() {
    return fs::path(document().display_name()).stem().string();
  }

  void export_document(bool pdf) {
    const std::string extension = pdf ? ".pdf" : ".html";
    Fl_Native_File_Chooser fc;
    fc.title(pdf ? _("Export as PDF") : _("Export as HTML"));
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    fc.filter(pdf ? "PDF\t*.pdf" : "HTML\t*.{html,htm}");
    const std::string dir = folder().empty() ? "." : folder();
    fc.directory(dir.c_str());
    const std::string name = name_without_extension() + extension;
    fc.preset_file(name.c_str());
    if (fc.show() != 0) return;
    std::string path = fc.filename();
    std::error_code ec;
    if (fs::path(path).extension().empty()) {
      path += extension;
      // the chooser asked about the name without the extension
      if (fs::exists(path, ec) &&
          glimmer::ask_choice(_("\"%s\" already exists.\nOverwrite it?"), _("Cancel"),
                              _("Overwrite"), nullptr,
                              fs::path(path).filename().c_str()) != 1)
        return;
    }
    if (fs::equivalent(path, document().path(), ec)) {
      glimmer::ask_alert(_("That is the document itself: choose another name."));
      return;
    }
    std::string error;
    const bool ok = with_html([&](const std::string &html) {
      if (pdf) {
        int pages;
        return writer::write_pdf(html, folder(), path, name_without_extension(),
                                 writer::locale_paper(), pages, error);
      }
      return glimmer::write_file(path,
                                 writer::standalone_html(html, folder(), name_without_extension()),
                                 error);
    });
    if (!ok) glimmer::ask_alert(_("Could not save \"%s\":\n%s"), path.c_str(), error.c_str());
  }

  // A PDF sent to the default printer with lp.
  void print() {
    if (print_job_.running()) return;
    if (!edelib::have_program("lp")) {
      glimmer::ask_alert(_("Printing needs the program lp (cups-client), which is not installed."));
      return;
    }
    const char *tmp = std::getenv("XDG_RUNTIME_DIR");
    std::string file = std::string(tmp && *tmp ? tmp : "/tmp") + "/ede-writer-print-XXXXXX";
    const int fd = mkstemp(file.data());
    if (fd < 0) {
      glimmer::ask_alert(_("Can't print. Check that a printer is set up."));
      return;
    }
    close(fd);
    print_file_ = file;
    std::string error;
    int pages = 0;
    const std::string title = name_without_extension();
    const bool ok = with_html([&](const std::string &html) {
      return writer::write_pdf(html, folder(), file, title, writer::locale_paper(), pages, error);
    });
    if (!ok) {
      glimmer::ask_alert(_("Could not save \"%s\":\n%s"), file.c_str(), error.c_str());
      remove_print_file();
      return;
    }
    if (glimmer::ask_choice(_("Print \"%s\" on the default printer?\nPages: %d"), _("Cancel"),
                            _("Print"), nullptr, title.c_str(), pages) != 1 ||
        !print_job_.start({"lp", "-t", title, "--", file})) {
      remove_print_file();
      return;
    }
    Fl::add_timeout(0.2, print_cb, this);
  }

  static void print_cb(void *self) {
    WriterWindow *w = static_cast<WriterWindow *>(self);
    if (!w->print_job_.poll()) {
      Fl::repeat_timeout(0.2, print_cb, self);
      return;
    }
    w->remove_print_file();
    if (w->print_job_.succeeded())
      glimmer::ask_message(_("The document was sent to the printer."));
    else
      glimmer::ask_alert(_("Can't print. Check that a printer is set up.\n%s"),
                         w->print_job_.errors().c_str());
  }

  void remove_print_file() {
    if (print_file_.empty()) return;
    unlink(print_file_.c_str());
    print_file_.clear();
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

  // Code inside a line, or a block of code for whole lines.
  void code() {
    int start, end;
    Fl_Text_Buffer *b = document().buffer();
    if (!b->selection_position(&start, &end)) start = end = editor().insert_position();
    const std::string out = writer::toggle_code(range(start, end));
    const int size = (int)out.size();
    if (start == end) replace(start, end, out, size / 2, size / 2);
    else replace(start, end, out, 0, size);
  }

  void insert_link() {
    Fl_Text_Buffer *b = document().buffer();
    int start, end;
    if (!b->selection_position(&start, &end)) start = end = editor().insert_position();
    const std::string selected = range(start, end);
    const char *typed = glimmer::ask_input("%s", "https://", _("Address of the link:"));
    if (!typed || !*typed) return;
    const std::string out = writer::web_link(selected, typed);
    replace(start, end, out, (int)out.size(), (int)out.size());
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
