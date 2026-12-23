// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "preview.h"

#include "markdown.h"

#include <FL/Fl.H>

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

Preview::Preview(int x, int y, int w, int h) : Fl_Help_View(x, y, w, h) {
  textfont(FL_HELVETICA);
  textsize(FL_NORMAL_SIZE);
  const char *tmp = std::getenv("XDG_RUNTIME_DIR");
  std::string pattern = std::string(tmp && *tmp ? tmp : "/tmp") + "/ede-writer-XXXXXX";
  if (mkdtemp(pattern.data())) work_dir_ = pattern;  // without it charts are tables
}

Preview::~Preview() {
  if (worker_.joinable()) worker_.join();
  value(nullptr);
  std::error_code ec;
  if (!work_dir_.empty()) fs::remove_all(work_dir_, ec);
}

int Preview::chart_width() const {
  // in steps, so that the charts are not drawn again at every pixel of a resize
  int room = (w() - 40) / 40 * 40;
  return std::clamp(room, 320, 640);
}

void Preview::show_markdown(std::string text, std::string dir, bool follow_end,
                            bool new_document) {
  next_ = {std::move(text), std::move(dir), follow_end, new_document || (waiting_ && next_.new_document)};
  waiting_ = true;
  if (!worker_.joinable()) start();
}

void Preview::start() {
  running_ = std::move(next_);
  waiting_ = false;
  new_charts_.clear();
  if (!work_dir_.empty()) {
    // a folder for each render: FLTK keeps the pictures by their path
    new_charts_ = work_dir_ + "/" + std::to_string(++renders_);
    std::error_code ec;
    if (!fs::create_directory(new_charts_, ec)) new_charts_.clear();
  }
  ede::MarkdownOptions options;
  options.document_dir = running_.dir;
  options.chart_dir = new_charts_;
  options.chart_width = chart_width();
  // lower than this the title, the key and the numbers run into each other
  options.chart_height = std::max(options.chart_width * 9 / 16, 260);
  if (running_.dir.empty()) {
    // no folder yet: no file of any folder may be read
    options.document_dir = "/dev/null";
  }
  worker_ = std::thread([this, options] {
    html_ = ede::markdown_to_html(running_.text, options);
    Fl::awake(done, this);
  });
}

void Preview::done(void *self) {
  Preview *p = static_cast<Preview *>(self);
  if (!p->worker_.joinable()) return;
  p->worker_.join();
  int top = p->running_.new_document ? 0 : p->topline();
  p->value(p->html_.c_str());
  p->topline(p->running_.follow_end ? std::max(0, p->size() - p->h()) : top);
  std::error_code ec;
  if (!p->shown_charts_.empty()) fs::remove_all(p->shown_charts_, ec);
  p->shown_charts_ = p->new_charts_;
  if (p->waiting_) p->start();
}
