/*
 * SPDX-FileCopyrightText: 2026 Jose Reina Leon
 * SPDX-License-Identifier: LGPL-2.0-or-later
 *
 * Program of the "version-arg" test: with --version, EDE_APPLICATION prints "name version" and
 * exits before it starts anything (no display needed).
 */
#include <edelib/Ede.h>
#include <stdio.h>

int main(int argc, char **argv) {
	(void)argc;
	(void)argv;
	EDE_APPLICATION("version-test");
	puts("EDE_APPLICATION did not handle --version");
	return 1;
}
