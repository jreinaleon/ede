// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MonthGrid.h"

#include <stdio.h>

using namespace std::chrono;

static int failed = 0;

static void check(year_month m, int first_weekday, year_month_day want) {
	const year_month_day got{month_grid::first_cell(m, first_weekday)};
	if(got == want) return;
	printf("FAIL %d-%u week starting on %d: got %u/%u\n", (int)m.year(), (unsigned)m.month(),
		   first_weekday, (unsigned)got.month(), (unsigned)got.day());
	failed++;
}

int main(void) {
	/* December 2026 starts on a Tuesday */
	check(2026y / December, 1, 2026y / November / 30);
	check(2026y / December, 0, 2026y / November / 29);
	/* a month that starts on the first day of the week starts its own grid */
	check(2026y / June, 1, 2026y / June / 1);
	check(2026y / February, 0, 2026y / February / 1);
	/* across the year */
	check(2027y / January, 1, 2026y / December / 28);

	/* six weeks always hold the whole month, whatever the first day */
	for(int fw = 0; fw < 7; fw++)
		for(year_month m = 2024y / January; m < 2030y / January; m += months{1}) {
			const sys_days first = month_grid::first_cell(m, fw);
			const sys_days end = first + days{month_grid::CELLS - 1};
			if((int)weekday{first}.c_encoding() != fw || first > sys_days{m / 1d} || end < sys_days{m / last}) {
				printf("FAIL %d-%u, first weekday %d\n", (int)m.year(), (unsigned)m.month(), fw);
				failed++;
			}
		}

	return failed ? 1 : 0;
}
