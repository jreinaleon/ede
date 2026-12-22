// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A sheet of text cells; a cell that starts with '=' is a formula.
//
// Formulas: numbers, + - * /, unary minus, parentheses, references (A1),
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

} // namespace ede

#endif
