// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The three things ede-alarms does: the window, the background program and the ringing

#pragma once

#include <ctime>
#include <string>

// the file of the alarms of this user
std::string the_book();
// the time of day as the desktop shows it (12 or 24 hours)
std::string clock_time(std::time_t when);
bool clock_24h();

int run_window(int argc, char **argv);
int run_watch();
int run_ring(bool timer, unsigned id, std::time_t when, bool missed);
