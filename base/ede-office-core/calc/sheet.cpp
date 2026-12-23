// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "sheet.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>

namespace ede {

const char *const ERR_SYNTAX = "#SYNTAX!";
const char *const ERR_NAME = "#NAME?";
const char *const ERR_REF = "#REF!";
const char *const ERR_VALUE = "#VALUE!";
const char *const ERR_DIV = "#DIV/0!";
const char *const ERR_CYCLE = "#CYCLE!";
const char *const ERR_NUM = "#NUM!";

namespace {

const int MAX_DEPTH = 100;          // nesting inside one formula
const size_t MAX_FORMULA = 4096;    // characters
const size_t MAX_TERMS = 50000000;  // cells referenced by all the formulas

struct Expr {
  enum Kind { NUMBER, REF, RANGE, NEGATE, BINARY, SUM, AVERAGE, ERROR } kind;
  double number = 0;
  char op = 0;
  size_t row = 0, col = 0, row2 = 0, col2 = 0;
  const char *error = nullptr;
  std::vector<std::unique_ptr<Expr>> args;
  explicit Expr(Kind k) : kind(k) {}
};
typedef std::unique_ptr<Expr> ExprPtr;

class Parser {
public:
  explicit Parser(const std::string &s) : s_(s) {}

  ExprPtr parse() {
    ExprPtr e = sum(0);
    skip();
    if (pos_ != s_.size()) fail(ERR_SYNTAX);
    if (error_) {
      e.reset(new Expr(Expr::ERROR));
      e->error = error_;
    }
    return e;
  }

private:
  const std::string &s_;
  size_t pos_ = 1; // after '='
  const char *error_ = nullptr;

  ExprPtr fail(const char *error) {
    if (!error_) error_ = error;
    return ExprPtr(new Expr(Expr::NUMBER));
  }
  void skip() { while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t')) pos_++; }
  bool eat(char c) {
    skip();
    if (pos_ < s_.size() && s_[pos_] == c) { pos_++; return true; }
    return false;
  }
  static bool is_digit(char c) { return c >= '0' && c <= '9'; }
  static bool is_alpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

  ExprPtr binary(char op, ExprPtr a, ExprPtr b) {
    ExprPtr e(new Expr(Expr::BINARY));
    e->op = op;
    e->args.push_back(std::move(a));
    e->args.push_back(std::move(b));
    return e;
  }

  // a long chain "a+b+c+..." builds a deep tree; MAX_FORMULA bounds its depth
  ExprPtr sum(int depth) {
    ExprPtr e = product(depth);
    for (;;) {
      if (eat('+')) e = binary('+', std::move(e), product(depth));
      else if (eat('-')) e = binary('-', std::move(e), product(depth));
      else return e;
    }
  }
  ExprPtr product(int depth) {
    ExprPtr e = factor(depth);
    for (;;) {
      if (eat('*')) e = binary('*', std::move(e), factor(depth));
      else if (eat('/')) e = binary('/', std::move(e), factor(depth));
      else return e;
    }
  }

  // letters and digits of a cell name; false if it is not one
  bool cell(size_t &row, size_t &col) {
    skip();
    size_t p = pos_, c = 0, r = 0, letters = 0, digits = 0;
    if (p < s_.size() && s_[p] == '$') p++;
    while (p < s_.size() && is_alpha(s_[p]) && letters < 4) {
      c = c * 26 + (std::toupper((unsigned char)s_[p]) - 'A' + 1);
      p++, letters++;
    }
    if (p < s_.size() && s_[p] == '$') p++;
    while (p < s_.size() && is_digit(s_[p]) && digits < 8) {
      r = r * 10 + (s_[p] - '0');
      p++, digits++;
    }
    if (!letters || letters > 3 || !digits || digits > 7 || !r) return false;
    if (p < s_.size() && (is_alpha(s_[p]) || is_digit(s_[p]))) return false;
    pos_ = p;
    row = r - 1;
    col = c - 1;
    return true;
  }

  ExprPtr factor(int depth) {
    if (depth > MAX_DEPTH) return fail(ERR_SYNTAX);
    if (eat('-')) {
      ExprPtr e(new Expr(Expr::NEGATE));
      e->args.push_back(factor(depth + 1));
      return e;
    }
    if (eat('+')) return factor(depth + 1);
    if (eat('(')) {
      ExprPtr e = sum(depth + 1);
      if (!eat(')')) return fail(ERR_SYNTAX);
      return e;
    }
    skip();
    if (pos_ >= s_.size()) return fail(ERR_SYNTAX);
    // what a copy or a deletion leaves in place of a lost reference
    if (s_.compare(pos_, 5, ERR_REF) == 0) {
      pos_ += 5;
      ExprPtr e(new Expr(Expr::ERROR));
      e->error = ERR_REF;
      return e;
    }
    if (is_digit(s_[pos_]) || s_[pos_] == '.') return number();
    if (!is_alpha(s_[pos_]) && s_[pos_] != '$') return fail(ERR_SYNTAX);

    ExprPtr ref(new Expr(Expr::REF));
    if (cell(ref->row, ref->col)) return ref;
    if (!is_alpha(s_[pos_])) return fail(ERR_SYNTAX); // a '$' with no cell

    std::string name;
    while (pos_ < s_.size() && is_alpha(s_[pos_]))
      name += (char)std::toupper((unsigned char)s_[pos_++]);
    Expr::Kind kind;
    if (name == "SUM" || name == "SUMA") kind = Expr::SUM;
    else if (name == "AVG" || name == "MEDIA") kind = Expr::AVERAGE;
    else return fail(ERR_NAME);
    if (!eat('(')) return fail(ERR_SYNTAX);
    ExprPtr call(new Expr(kind));
    do {
      call->args.push_back(argument(depth + 1));
    } while (eat(',') || eat(';'));
    if (!eat(')')) return fail(ERR_SYNTAX);
    return call;
  }

  // inside a function a range is allowed
  ExprPtr argument(int depth) {
    size_t start = pos_, r1, c1, r2, c2;
    if (cell(r1, c1) && eat(':')) {
      if (!cell(r2, c2)) return fail(ERR_SYNTAX);
      ExprPtr e(new Expr(Expr::RANGE));
      e->row = std::min(r1, r2);
      e->row2 = std::max(r1, r2);
      e->col = std::min(c1, c2);
      e->col2 = std::max(c1, c2);
      return e;
    }
    pos_ = start;
    return sum(depth);
  }

  ExprPtr number() {
    size_t start = pos_;
    while (pos_ < s_.size() && (is_digit(s_[pos_]) || s_[pos_] == '.')) pos_++;
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
      pos_++;
      if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) pos_++;
      while (pos_ < s_.size() && is_digit(s_[pos_])) pos_++;
    }
    ExprPtr e(new Expr(Expr::NUMBER));
    if (!parse_number(s_.substr(start, pos_ - start), e->number)) return fail(ERR_SYNTAX);
    return e;
  }
};

struct Value {
  enum Kind { EMPTY, NUMBER, TEXT, ERROR } kind = EMPTY;
  double number = 0;
  const char *error = nullptr;
  const std::string *text = nullptr; // points into the input table
  static Value num(double n) {
    Value v;
    if (!std::isfinite(n)) return err(ERR_NUM);
    v.kind = NUMBER;
    v.number = n;
    return v;
  }
  static Value err(const char *e) {
    Value v;
    v.kind = ERROR;
    v.error = e;
    return v;
  }
};

struct Cell {
  Value value;
  ExprPtr formula;
  enum State { TODO, ACTIVE, DONE } state = DONE;
};

class Evaluator {
public:
  explicit Evaluator(const Table &t) : cells_(t.size()) {
    for (size_t r = 0; r < t.size(); r++) {
      cells_[r] = std::vector<Cell>(t[r].size());
      for (size_t c = 0; c < t[r].size(); c++) {
        const std::string &text = t[r][c];
        Cell &cell = cells_[r][c];
        double n;
        if (!text.empty() && text[0] == '=') {
          if (text.size() > MAX_FORMULA) cell.value = Value::err(ERR_SYNTAX);
          else {
            cell.formula = Parser(text).parse();
            cell.state = Cell::TODO;
          }
        } else if (parse_number(text, n)) {
          cell.value = Value::num(n);
        } else if (!text.empty()) {
          cell.value.kind = Value::TEXT;
          cell.value.text = &text;
        }
      }
    }
  }

  // Depth first with an explicit stack: a running total over thousands of rows
  // must not overflow the program's stack.
  void run() {
    for (size_t r = 0; r < cells_.size(); r++)
      for (size_t c = 0; c < cells_[r].size(); c++)
        if (cells_[r][c].state == Cell::TODO) solve(&cells_[r][c]);
  }

  const Cell &cell(size_t r, size_t c) const { return cells_[r][c]; }

private:
  std::vector<std::vector<Cell>> cells_;
  size_t terms_ = 0;

  struct Frame {
    Cell *cell;
    std::vector<Cell *> needs;
    size_t next;
    bool cycle;
  };

  void collect(const Expr &e, std::vector<Cell *> &out) {
    if (e.kind == Expr::REF || e.kind == Expr::RANGE) {
      size_t r2 = e.kind == Expr::REF ? e.row : e.row2;
      size_t c2 = e.kind == Expr::REF ? e.col : e.col2;
      for (size_t r = e.row; r <= r2 && r < cells_.size(); r++)
        for (size_t c = e.col; c <= c2 && c < cells_[r].size(); c++) {
          if (++terms_ > MAX_TERMS) return;
          if (cells_[r][c].state != Cell::DONE) out.push_back(&cells_[r][c]);
        }
    }
    for (const auto &a : e.args) collect(*a, out);
  }

  Frame open(Cell *cell) {
    Frame f;
    f.cell = cell;
    f.next = 0;
    f.cycle = false;
    cell->state = Cell::ACTIVE;
    collect(*cell->formula, f.needs);
    return f;
  }

  void solve(Cell *first) {
    std::vector<Frame> stack;
    stack.push_back(open(first));
    while (!stack.empty()) {
      Frame &f = stack.back();
      if (f.next < f.needs.size()) {
        Cell *need = f.needs[f.next++];
        if (need->state == Cell::TODO) stack.push_back(open(need)); // f is invalid now
        else if (need->state == Cell::ACTIVE) f.cycle = true;
        continue;
      }
      Cell *cell = f.cell;
      if (f.cycle) cell->value = Value::err(ERR_CYCLE);
      else if (terms_ > MAX_TERMS) cell->value = Value::err(ERR_NUM);
      else {
        cell->value = eval(*cell->formula);
        if (cell->value.kind == Value::EMPTY) cell->value = Value::num(0); // =A9
      }
      cell->state = Cell::DONE;
      stack.pop_back();
    }
  }

  Value at(size_t r, size_t c) const {
    if (r >= cells_.size() || c >= cells_[r].size()) return Value();
    return cells_[r][c].value;
  }

  // a value used by an operator
  Value operand(const Expr &e) {
    Value v = eval(e);
    if (v.kind == Value::EMPTY) return Value::num(0);
    if (v.kind == Value::TEXT) return Value::err(ERR_VALUE);
    return v;
  }

  Value eval(const Expr &e) {
    switch (e.kind) {
    case Expr::NUMBER: return Value::num(e.number);
    case Expr::REF: return at(e.row, e.col);
    case Expr::RANGE: return Value::err(ERR_VALUE); // only handled by total()
    case Expr::ERROR: return Value::err(e.error);
    case Expr::NEGATE: {
      Value v = operand(*e.args[0]);
      return v.kind == Value::ERROR ? v : Value::num(-v.number);
    }
    case Expr::BINARY: {
      Value a = operand(*e.args[0]);
      if (a.kind == Value::ERROR) return a;
      Value b = operand(*e.args[1]);
      if (b.kind == Value::ERROR) return b;
      if (e.op == '+') return Value::num(a.number + b.number);
      if (e.op == '-') return Value::num(a.number - b.number);
      if (e.op == '*') return Value::num(a.number * b.number);
      if (b.number == 0) return Value::err(ERR_DIV);
      return Value::num(a.number / b.number);
    }
    case Expr::SUM:
    case Expr::AVERAGE: return total(e);
    }
    return Value::err(ERR_SYNTAX);
  }

  Value total(const Expr &e) {
    double sum = 0;
    size_t count = 0;
    const char *error = nullptr;
    auto add = [&](const Value &v) {
      if (v.kind == Value::NUMBER) { sum += v.number; count++; }
      else if (v.kind == Value::ERROR && !error) error = v.error;
    };
    for (const auto &a : e.args) {
      if (a->kind == Expr::RANGE) {
        for (size_t r = a->row; r <= a->row2 && r < cells_.size(); r++)
          for (size_t c = a->col; c <= a->col2 && c < cells_[r].size(); c++)
            add(cells_[r][c].value);
      } else {
        add(eval(*a));
      }
    }
    if (error) return Value::err(error);
    if (e.kind == Expr::SUM) return Value::num(sum);
    if (!count) return Value::err(ERR_DIV);
    return Value::num(sum / count);
  }
};

// ------------------------------------------------------------ rewriting formulas

const long MAX_ROW = 9999999; // the longest reference the parser reads
const long MAX_COL = 26 + 26 * 26 + 26 * 26 * 26 - 1; // ZZZ

struct Ref {
  size_t begin = 0, end = 0; // in the text
  long row = 0, col = 0;
  bool fixed_row = false, fixed_col = false;
};

bool is_letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool is_number(char c) { return c >= '0' && c <= '9'; }

bool ref_at(const std::string &s, size_t p, Ref &ref) {
  ref = Ref();
  ref.begin = p;
  long col = 0, row = 0;
  int letters = 0, digits = 0;
  if (p < s.size() && s[p] == '$') ref.fixed_col = true, p++;
  while (p < s.size() && is_letter(s[p]) && letters < 4)
    col = col * 26 + (std::toupper((unsigned char)s[p++]) - 'A' + 1), letters++;
  if (p < s.size() && s[p] == '$') ref.fixed_row = true, p++;
  while (p < s.size() && is_number(s[p]) && digits < 8) row = row * 10 + (s[p++] - '0'), digits++;
  if (!letters || letters > 3 || !digits || digits > 7 || !row) return false;
  if (p < s.size() && (is_letter(s[p]) || is_number(s[p]))) return false;
  ref.row = row - 1;
  ref.col = col - 1;
  ref.end = p;
  return true;
}

std::string ref_text(const Ref &r) {
  if (r.row < 0 || r.col < 0 || r.row > MAX_ROW - 1 || r.col > MAX_COL) return ERR_REF;
  return (r.fixed_col ? "$" : "") + column_name((size_t)r.col) + (r.fixed_row ? "$" : "") +
         std::to_string(r.row + 1);
}

// Calls change() with every reference, or pair of the ends of a range, and puts
// what it returns in its place.
template <typename Change> std::string rewrite(const std::string &s, Change change) {
  if (s.empty() || s[0] != '=') return s;
  std::string out = "=";
  size_t i = 1;
  while (i < s.size()) {
    char c = s[i];
    if (!is_letter(c) && !is_number(c) && c != '$' && c != '.') {
      out += c;
      i++;
      continue;
    }
    Ref a, b;
    if (ref_at(s, i, a)) {
      size_t p = a.end;
      while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) p++;
      if (p < s.size() && s[p] == ':') {
        p++;
        while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) p++;
        if (ref_at(s, p, b)) {
          out += change(a, &b);
          i = b.end;
          continue;
        }
      }
      out += change(a, nullptr);
      i = a.end;
      continue;
    }
    // a whole word or number, so that the "e5" of "1e5" is not taken for a cell
    while (i < s.size() && (is_letter(s[i]) || is_number(s[i]) || s[i] == '$' || s[i] == '.'))
      out += s[i++];
  }
  return out;
}

} // namespace

std::string column_name(size_t col) {
  std::string name;
  for (size_t n = col + 1; n; n = (n - 1) / 26) name.insert(name.begin(), (char)('A' + (n - 1) % 26));
  return name;
}

std::string formula_shift(const std::string &text, long drows, long dcols) {
  auto move = [&](Ref r) {
    if (!r.fixed_row) r.row += drows;
    if (!r.fixed_col) r.col += dcols;
    return ref_text(r);
  };
  return rewrite(text, [&](const Ref &a, const Ref *b) {
    if (!b) return move(a);
    std::string first = move(a), second = move(*b);
    if (first == ERR_REF || second == ERR_REF) return std::string(ERR_REF);
    return first + ":" + second;
  });
}

std::string formula_adjust(const std::string &text, bool rows, size_t at, long count) {
  const long from = (long)at, gone = count < 0 ? -count : 0;
  return rewrite(text, [&](const Ref &a, const Ref *b) {
    Ref r1 = a, r2 = b ? *b : a;
    long &v1 = rows ? r1.row : r1.col;
    long &v2 = rows ? r2.row : r2.col;
    if (!gone) {
      if (v1 >= from) v1 += count;
      if (v2 >= from) v2 += count;
    } else {
      // the ends in order, whichever way the range was written
      long &low = v1 <= v2 ? v1 : v2;
      long &high = v1 <= v2 ? v2 : v1;
      if (low >= from && high < from + gone) return std::string(ERR_REF);
      const long new_low = low < from ? low : low >= from + gone ? low - gone : from;
      const long new_high = high < from ? high : high >= from + gone ? high - gone : from - 1;
      low = new_low;
      high = new_high;
    }
    std::string first = ref_text(r1);
    if (!b) return first;
    std::string second = ref_text(r2);
    if (first == ERR_REF || second == ERR_REF) return std::string(ERR_REF);
    return first + ":" + second;
  });
}

Table sheet_evaluate(const Table &cells) {
  Evaluator evaluator(cells);
  evaluator.run();
  Table out = cells;
  for (size_t r = 0; r < cells.size(); r++)
    for (size_t c = 0; c < cells[r].size(); c++) {
      if (cells[r][c].empty() || cells[r][c][0] != '=') continue;
      const Value &v = evaluator.cell(r, c).value;
      if (v.kind == Value::ERROR) out[r][c] = v.error;
      else if (v.kind == Value::TEXT) out[r][c] = *v.text; // "=A1" shows the text of A1
      else out[r][c] = format_number(v.number);
    }
  return out;
}

} // namespace ede
