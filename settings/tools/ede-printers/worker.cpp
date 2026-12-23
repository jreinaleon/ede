// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include <edelib/Nls.h>
#include <config.h>

#include "worker.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>

#include <cstring>
#include <thread>

namespace {

// ---------------------------------------------------------------- the password of the server
// libcups asks for it in the thread that made the request, which waits while the window asks

struct Question {
	std::string user, password, prompt;
	bool done = false, accepted = false;
	std::mutex mutex;
	std::condition_variable answered;
	Fl_Double_Window *window = nullptr;
	Fl_Input *who = nullptr;
	Fl_Secret_Input *secret = nullptr;
};

thread_local int attempts = 0;  // of the task being run

void wipe(std::string &s) {
	explicit_bzero(s.data(), s.size());
	s.clear();
}

void answer(Question &q, bool accepted) {
	q.window->hide();
	Fl::delete_widget(q.window);
	std::lock_guard lock(q.mutex);
	q.accepted = accepted;
	if (accepted) {
		q.user = q.who->value();
		q.password = q.secret->value();
	}
	q.secret->value("");
	q.done = true;
	q.answered.notify_one();
}

void ask(void *p) {
	Question &q = *static_cast<Question *>(p);
	Fl_Group::current(nullptr);
	q.window = new Fl_Double_Window(360, 150, _("Password required"));
	auto *text = new Fl_Box(10, 8, 340, 40, _("The printing server asks for the password of a user who may manage printers."));
	text->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	q.who = new Fl_Input(110, 52, 240, 25, _("User:"));
	q.who->value(q.user.c_str());
	q.secret = new Fl_Secret_Input(110, 82, 240, 25, _("Password:"));
	auto *cancel = new Fl_Button(150, 115, 95, 25, _("Cancel"));
	auto *ok = new Fl_Return_Button(255, 115, 95, 25, _("OK"));
	cancel->callback([](Fl_Widget *, void *d) { answer(*static_cast<Question *>(d), false); }, &q);
	ok->callback([](Fl_Widget *, void *d) { answer(*static_cast<Question *>(d), true); }, &q);
	q.window->callback([](Fl_Widget *, void *d) { answer(*static_cast<Question *>(d), false); }, &q);
	q.window->end();
	q.window->set_modal();
	q.window->hotspot(q.secret);
	q.window->show();
	q.secret->take_focus();
}

const char *password(const char *, http_t *, const char *, const char *, void *) {
	static std::mutex one_at_a_time;
	static thread_local std::string given;
	wipe(given);
	// after three wrong ones the request fails
	if (++attempts > 3) return nullptr;
	std::lock_guard turn(one_at_a_time);
	Question q;
	q.user = cupsUser();
	Fl::awake(ask, &q);
	std::unique_lock lock(q.mutex);
	q.answered.wait(lock, [&] { return q.done; });
	if (!q.accepted) {
		attempts = 3;
		return nullptr;
	}
	cupsSetUser(q.user.c_str());
	given = std::move(q.password);
	return given.c_str();
}

void finish(void *p) {
	std::unique_ptr<Worker::Done> done(static_cast<Worker::Done *>(p));
	(*done)();
}

}  // namespace

Worker::Worker() {
	std::thread(&Worker::run, this).detach();
}

void Worker::post(Task task) {
	std::lock_guard lock(mutex);
	tasks.push_back(std::move(task));
	wake.notify_one();
}

void Worker::run() {
	cupsSetPasswordCB2(password, nullptr);
	printers::Server server;
	for (;;) {
		Task task;
		{
			std::unique_lock lock(mutex);
			wake.wait(lock, [this] { return !tasks.empty(); });
			task = std::move(tasks.front());
			tasks.pop_front();
		}
		attempts = 0;
		auto done = std::make_unique<Done>(task(server));
		if (*done && Fl::awake(finish, done.get()) == 0) done.release();
	}
}
