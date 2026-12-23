// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/* The days a month view shows: six whole weeks, with no window (tests/month_grid_test.cpp) */

#ifndef EDE_CLOCK_MONTHGRID_H
#define EDE_CLOCK_MONTHGRID_H

#include <chrono>

namespace month_grid {

constexpr int CELLS = 42;

/*
 * The first of the six weeks shown for month m: the week that holds the 1st.
 * first_weekday: 0 = Sunday ... 6 = Saturday.
 */
inline std::chrono::sys_days first_cell(std::chrono::year_month m, int first_weekday) {
	namespace ch = std::chrono;
	const ch::sys_days first{m / ch::day{1}};
	const int weekday = (int)ch::weekday{first}.c_encoding();
	return first - ch::days{(weekday - first_weekday + 7) % 7};
}

}

#endif
