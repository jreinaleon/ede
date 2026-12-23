// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A thread that talks to CUPS, so that a slow server or printer never stops the window

#pragma once

#include "printers.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

class Worker {
public:
	// What is left to do in the window when a task ends
	using Done = std::function<void()>;
	using Task = std::function<Done(printers::Server &)>;

	// Starts the thread; it lives as long as the program, so a Worker is never destroyed
	Worker();
	Worker(const Worker &) = delete;
	Worker &operator=(const Worker &) = delete;

	void post(Task task);

private:
	std::mutex mutex;
	std::condition_variable wake;
	std::deque<Task> tasks;

	void run();
};
