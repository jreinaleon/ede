// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The sheet being edited: the texts of its cells, their values, the CSV file and
// what can be undone. No window.
#ifndef EDE_SHEET_MODEL_H
#define EDE_SHEET_MODEL_H

#include <deque>
#include <string>
#include <vector>

#include "FileText.h"
#include "sheet.h"

namespace sheetapp {

// safeguards, not settings
constexpr int MAX_ROWS = 100000;
constexpr int MAX_COLS = 702;                  // A to ZZ
constexpr std::size_t MAX_CELLS = 500000;      // of the rectangle that is saved
constexpr std::size_t MAX_FILE = 8 * 1024 * 1024;

// a rectangle of cells, both corners included
struct Area {
  int top = 0, left = 0, bottom = 0, right = 0;
  int rows() const { return bottom - top + 1; }
  int cols() const { return right - left + 1; }
};

enum class Error { None, NotAFile, Read, Write, TooLarge, Binary };

class Model {
public:
  const std::string &text(int row, int col) const;  // as typed
  const std::string &value(int row, int col) const; // formulas worked out
  // the size of the rectangle that holds every non-empty cell
  int used_rows() const { return used_rows_; }
  int used_cols() const { return used_cols_; }

  // Each of these is one step of undo. They return false, and change nothing,
  // if the sheet would not fit the limits above.
  bool set(int row, int col, const std::string &text);
  // puts block at the top left corner; formulas move by drows and dcols. A
  // block that fits a whole number of times in the area fills it.
  bool paste(const Area &area, const ede::Table &block, long drows = 0, long dcols = 0, bool shift = false);
  bool clear(const Area &area);
  bool fill_down(const Area &area);  // the first row over the rest
  bool fill_right(const Area &area); // the first column over the rest
  bool insert(bool rows, int at, int count);
  bool remove(bool rows, int at, int count);

  // the cells that changed, or false if there is nothing to undo
  bool undo(Area *changed = nullptr);
  bool redo(Area *changed = nullptr);
  bool can_undo() const { return !undo_.empty(); }
  bool can_redo() const { return !redo_.empty(); }
  bool modified() const { return state_ != saved_; }

  // the text of the cells (typed, or values) of an area
  ede::Table block(const Area &area, bool values) const;

  void new_sheet();
  // On failure the sheet stays as it was and why holds the system's words.
  Error load(const std::string &path, std::string &why);
  Error save(const std::string &path, std::string &why);
  const std::string &path() const { return path_; }
  void set_path(const std::string &path) { path_ = path; } // a file that does not exist yet
  // characters the encoding of the file could not hold in the last save
  int lost() const { return lost_; }

private:
  struct Change {
    int row, col;
    std::string before, after;
  };
  struct Step {
    std::vector<Change> changes;
    long from = 0, to = 0; // state before and after
  };

  ede::Table cells_, values_; // ragged: a missing cell is empty
  int used_rows_ = 0, used_cols_ = 0;
  std::deque<Step> undo_, redo_;
  std::size_t kept_ = 0; // changes held by both
  long state_ = 0, saved_ = 0, last_state_ = 0;
  std::string path_;
  glimmer::FileText format_; // encoding and line endings of the file
  int lost_ = 0;

  void put(int row, int col, const std::string &text);
  bool commit(std::vector<Change> &&changes);
  void apply(const Step &step, bool forward, Area *changed);
  void evaluate();
  bool rewrite(ede::Table &&next);
};

// what travels through the clipboard: cells separated by tabs, rows by lines
std::string tsv_write(const ede::Table &block);
ede::Table tsv_parse(const std::string &text);

} // namespace sheetapp

#endif
