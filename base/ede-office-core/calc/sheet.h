// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A sheet of text cells; a cell that starts with '=' is a formula.
//
// Formulas: numbers, + - * /, unary minus, parentheses, references (A1; a '$'
// before the column or the row keeps it when the formula is copied),
// SUM() and AVG() (also SUMA() and MEDIA()) of values and ranges (A1:B3),
// with ',' or ';' between arguments. Names are not case sensitive.
#ifndef EDE_SHEET_H
#define EDE_SHEET_H

#include "csv.h"

namespace ede {

// Errors shown as the value of a cell
extern const char *const ERR_SYNTAX; // #SYNTAX!
extern const char *const ERR_NAME;   // #NAME?
extern const char *const ERR_REF;    // #REF!
extern const char *const ERR_VALUE;  // #VALUE!
extern const char *const ERR_DIV;    // #DIV/0!
extern const char *const ERR_CYCLE;  // #CYCLE!
extern const char *const ERR_NUM;    // #NUM!

// Returns the table with every formula replaced by its value or by an error.
// An empty or missing cell counts as 0. SUM and AVG skip text cells inside
// ranges and references; text in an arithmetic operation is #VALUE!.
Table sheet_evaluate(const Table &cells);

// The letters of a column: 0 is "A", 26 is "AA".
std::string column_name(size_t col);

// A formula copied drows down and dcols to the right: references without '$'
// move with it, one that leaves the sheet becomes #REF!. Text that is not a
// formula is returned as it is.
std::string formula_shift(const std::string &text, long drows, long dcols);

// A formula after rows (or columns) were inserted (count > 0) before the one
// numbered at, from 0, or deleted (count < 0) starting there. References follow
// their cells, '$' or not; one to a deleted cell becomes #REF! and a range
// shrinks.
std::string formula_adjust(const std::string &text, bool rows, size_t at, long count);

} // namespace ede

#endif
