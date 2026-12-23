// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "model.h"

#include <algorithm>
#include <sys/stat.h>

namespace sheetapp {

namespace {

constexpr std::size_t MAX_STEPS = 200;
constexpr std::size_t MAX_KEPT = 1500000; // changed cells remembered for undo

const std::string EMPTY;

const std::string &at(const ede::Table &t, int row, int col) {
  if (row < 0 || col < 0 || (std::size_t)row >= t.size() || (std::size_t)col >= t[row].size()) return EMPTY;
  return t[row][col];
}

// rows and columns up to the last non-empty cell
void extent(const ede::Table &t, int &rows, int &cols) {
  rows = cols = 0;
  for (std::size_t r = 0; r < t.size(); r++)
    for (std::size_t c = t[r].size(); c > 0; c--)
      if (!t[r][c - 1].empty()) {
        rows = (int)r + 1;
        cols = std::max(cols, (int)c);
        break;
      }
}

bool fits(int rows, int cols) {
  return rows <= MAX_ROWS && cols <= MAX_COLS && (std::size_t)rows * (std::size_t)cols <= MAX_CELLS;
}

} // namespace

const std::string &Model::text(int row, int col) const { return at(cells_, row, col); }
const std::string &Model::value(int row, int col) const { return at(values_, row, col); }

void Model::put(int row, int col, const std::string &text) {
  if ((std::size_t)row >= cells_.size()) {
    if (text.empty()) return;
    cells_.resize(row + 1);
  }
  if ((std::size_t)col >= cells_[row].size()) {
    if (text.empty()) return;
    cells_[row].resize(col + 1);
  }
  cells_[row][col] = text;
}

void Model::evaluate() {
  extent(cells_, used_rows_, used_cols_);
  values_ = ede::sheet_evaluate(cells_);
}

// Makes the changes (only the cells that differ) and remembers them.
bool Model::commit(std::vector<Change> &&changes) {
  std::erase_if(changes, [](const Change &c) { return c.before == c.after; });
  if (changes.empty()) return true;
  int rows = used_rows_, cols = used_cols_;
  for (const Change &c : changes)
    if (!c.after.empty()) rows = std::max(rows, c.row + 1), cols = std::max(cols, c.col + 1);
  if (!fits(rows, cols)) return false;

  for (const Change &c : changes) put(c.row, c.col, c.after);
  for (const Step &s : redo_) kept_ -= s.changes.size();
  redo_.clear();
  Step step;
  step.from = state_;
  step.to = state_ = ++last_state_;
  kept_ += changes.size();
  step.changes = std::move(changes);
  undo_.push_back(std::move(step));
  // the last step is always kept
  while (undo_.size() > 1 && (undo_.size() > MAX_STEPS || kept_ > MAX_KEPT)) {
    kept_ -= undo_.front().changes.size();
    undo_.pop_front();
  }
  evaluate();
  return true;
}

bool Model::set(int row, int col, const std::string &text) {
  if (row < 0 || col < 0 || row >= MAX_ROWS || col >= MAX_COLS) return false;
  return commit({{row, col, this->text(row, col), text}});
}

bool Model::paste(const Area &area, const ede::Table &block, long drows, long dcols, bool shift) {
  int height = (int)std::min<std::size_t>(block.size(), MAX_ROWS + 1), width = 0;
  for (const auto &row : block) width = std::max(width, (int)std::min<std::size_t>(row.size(), MAX_COLS + 1));
  if (!height || !width) return true;
  // repeat over an area that is a whole number of blocks
  int down = area.rows() % height == 0 ? area.rows() / height : 1;
  int across = area.cols() % width == 0 ? area.cols() / width : 1;
  const long rows = (long)height * down, cols = (long)width * across;
  if (area.top + rows > MAX_ROWS || area.left + cols > MAX_COLS || (std::size_t)(rows * cols) > MAX_CELLS)
    return false;
  std::vector<Change> changes;
  for (long r = 0; r < rows; r++)
    for (long c = 0; c < cols; c++) {
      std::string text = at(block, (int)(r % height), (int)(c % width));
      if (shift) text = ede::formula_shift(text, drows + r / height * height, dcols + c / width * width);
      const int row = area.top + (int)r, col = area.left + (int)c;
      changes.push_back({row, col, this->text(row, col), std::move(text)});
    }
  return commit(std::move(changes));
}

bool Model::clear(const Area &area) {
  std::vector<Change> changes;
  for (int r = area.top; r <= area.bottom && r < used_rows_; r++)
    for (int c = area.left; c <= area.right && c < used_cols_; c++)
      changes.push_back({r, c, text(r, c), std::string()});
  return commit(std::move(changes));
}

bool Model::fill_down(const Area &area) {
  if (area.rows() < 2) return true;
  if ((std::size_t)area.rows() * (std::size_t)area.cols() > MAX_CELLS) return false;
  std::vector<Change> changes;
  for (int r = area.top + 1; r <= area.bottom; r++)
    for (int c = area.left; c <= area.right; c++)
      changes.push_back({r, c, text(r, c), ede::formula_shift(text(area.top, c), r - area.top, 0)});
  return commit(std::move(changes));
}

bool Model::fill_right(const Area &area) {
  if (area.cols() < 2) return true;
  if ((std::size_t)area.rows() * (std::size_t)area.cols() > MAX_CELLS) return false;
  std::vector<Change> changes;
  for (int r = area.top; r <= area.bottom; r++)
    for (int c = area.left + 1; c <= area.right; c++)
      changes.push_back({r, c, text(r, c), ede::formula_shift(text(r, area.left), 0, c - area.left)});
  return commit(std::move(changes));
}

// from the sheet as it is to next, as one step
bool Model::rewrite(ede::Table &&next) {
  int rows, cols;
  extent(next, rows, cols);
  if (!fits(rows, cols)) return false;
  rows = std::max(rows, used_rows_);
  cols = std::max(cols, used_cols_);
  std::vector<Change> changes;
  for (int r = 0; r < rows; r++)
    for (int c = 0; c < cols; c++)
      if (text(r, c) != at(next, r, c)) changes.push_back({r, c, text(r, c), at(next, r, c)});
  return commit(std::move(changes));
}

bool Model::insert(bool rows, int where, int count) {
  if (where < 0 || count <= 0) return false;
  if (count > (rows ? MAX_ROWS : MAX_COLS)) return false;
  ede::Table next = cells_;
  for (auto &row : next)
    for (std::string &cell : row) cell = ede::formula_adjust(cell, rows, where, count);
  if (rows) {
    if ((std::size_t)where < next.size()) next.insert(next.begin() + where, count, {});
  } else {
    for (auto &row : next)
      if ((std::size_t)where < row.size()) row.insert(row.begin() + where, count, std::string());
  }
  return rewrite(std::move(next));
}

bool Model::remove(bool rows, int where, int count) {
  if (where < 0 || count <= 0) return false;
  ede::Table next = cells_;
  for (auto &row : next)
    for (std::string &cell : row) cell = ede::formula_adjust(cell, rows, where, -count);
  auto cut = [&](auto &list) {
    if ((std::size_t)where >= list.size()) return;
    list.erase(list.begin() + where, list.begin() + std::min<std::size_t>(list.size(), (std::size_t)where + count));
  };
  if (rows) cut(next);
  else
    for (auto &row : next) cut(row);
  return rewrite(std::move(next));
}

void Model::apply(const Step &step, bool forward, Area *changed) {
  Area area{MAX_ROWS, MAX_COLS, 0, 0};
  for (const Change &c : step.changes) {
    put(c.row, c.col, forward ? c.after : c.before);
    area.top = std::min(area.top, c.row);
    area.left = std::min(area.left, c.col);
    area.bottom = std::max(area.bottom, c.row);
    area.right = std::max(area.right, c.col);
  }
  state_ = forward ? step.to : step.from;
  if (changed) *changed = area;
  evaluate();
}

bool Model::undo(Area *changed) {
  if (undo_.empty()) return false;
  apply(undo_.back(), false, changed);
  redo_.push_back(std::move(undo_.back()));
  undo_.pop_back();
  return true;
}

bool Model::redo(Area *changed) {
  if (redo_.empty()) return false;
  apply(redo_.back(), true, changed);
  undo_.push_back(std::move(redo_.back()));
  redo_.pop_back();
  return true;
}

ede::Table Model::block(const Area &area, bool values) const {
  ede::Table out(area.rows());
  for (int r = 0; r < area.rows(); r++)
    for (int c = 0; c < area.cols(); c++)
      out[r].push_back(values ? value(area.top + r, area.left + c) : text(area.top + r, area.left + c));
  return out;
}

void Model::new_sheet() { *this = Model(); }

Error Model::load(const std::string &path, std::string &why) {
  struct stat st {};
  if (::stat(path.c_str(), &st) == 0) {
    if (!S_ISREG(st.st_mode)) return Error::NotAFile;
    if ((std::size_t)st.st_size > MAX_FILE) return Error::TooLarge;
  }
  std::string bytes;
  if (!glimmer::read_file(path, bytes, why)) return Error::Read;
  if (bytes.size() > MAX_FILE) return Error::TooLarge;
  glimmer::FileText file = glimmer::decode_file(bytes);
  if (file.had_nul) return Error::Binary;
  ede::Table cells = ede::csv_parse(file.text);
  int rows, cols;
  extent(cells, rows, cols);
  if (!fits(rows, cols)) return Error::TooLarge;
  // empty fields beyond the last used column would only take memory
  cells.resize(rows);
  for (auto &row : cells)
    if (row.size() > (std::size_t)cols) row.resize(cols);

  new_sheet();
  cells_ = std::move(cells);
  path_ = path;
  format_ = std::move(file);
  format_.text.clear();
  evaluate();
  return Error::None;
}

Error Model::save(const std::string &path, std::string &why) {
  // a rectangle: every row with the same number of fields
  ede::Table out;
  if (used_rows_) out = block({0, 0, used_rows_ - 1, used_cols_ - 1}, false);
  glimmer::FileText file = format_;
  file.text = ede::csv_write(out);
  lost_ = 0;
  std::string bytes = glimmer::encode_file(file, lost_);
  // the old encoding can't hold what was typed: UTF-8 rather than losing it
  if (lost_) {
    file.encoding = "UTF-8";
    bytes = glimmer::encode_file(file, lost_);
    if (!lost_) format_.encoding = file.encoding;
  }
  if (!glimmer::write_file(path, bytes, why)) return Error::Write;
  path_ = path;
  saved_ = state_;
  return Error::None;
}

std::string tsv_write(const ede::Table &block) {
  std::string out;
  for (std::size_t r = 0; r < block.size(); r++) {
    if (r) out += '\n';
    for (std::size_t c = 0; c < block[r].size(); c++) {
      if (c) out += '\t';
      for (char ch : block[r][c]) out += ch == '\t' || ch == '\n' || ch == '\r' ? ' ' : ch;
    }
  }
  return out;
}

ede::Table tsv_parse(const std::string &text) {
  ede::Table table;
  std::vector<std::string> row;
  std::string field;
  for (char c : text) {
    if (c == '\t') {
      row.push_back(std::move(field));
      field.clear();
    } else if (c == '\n') {
      row.push_back(std::move(field));
      field.clear();
      table.push_back(std::move(row));
      row.clear();
      if (table.size() > (std::size_t)MAX_ROWS) return table;
    } else if (c != '\r') {
      field += c;
    }
  }
  if (!field.empty() || !row.empty()) {
    row.push_back(std::move(field));
    table.push_back(std::move(row));
  }
  return table;
}

} // namespace sheetapp
