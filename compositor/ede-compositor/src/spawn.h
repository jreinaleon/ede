// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdbool.h>

// Starts a program with execvp: no shell, the words of argv go as they are. The compositor
// does not wait for it here (SIGCHLD reaps it). Returns false if the fork failed.
bool spawn_argv(char *const *argv);
