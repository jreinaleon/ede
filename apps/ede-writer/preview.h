// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The preview of Writer: the document as HTML. It is made in a thread of its own, because a
// chart waits for gnuplot.
#ifndef EDE_WRITER_PREVIEW_H
#define EDE_WRITER_PREVIEW_H

#include <FL/Fl_Help_View.H>

#include <string>
#include <thread>

class Preview : public Fl_Help_View {
public:
  Preview(int x, int y, int w, int h);
  ~Preview() override;

  // The document to show. dir is its folder ("" for a document without file: nothing is
  // read). follow_end scrolls to the end, else the position is kept; another folder or
  // new_document starts at the top. Returns at once.
  void show_markdown(std::string text, std::string dir, bool follow_end, bool new_document);
  // Width the charts should have now.
  int chart_width() const;

private:
  struct Job {
    std::string text, dir;
    bool follow_end = false, new_document = false;
  };
  Job next_, running_;
  bool waiting_ = false;  // next_ is to be shown
  std::string work_dir_;  // private folder of the charts, removed at the end
  std::string shown_charts_, new_charts_, html_;
  unsigned renders_ = 0;
  std::thread worker_;

  void start();
  static void done(void *self);
};

#endif
