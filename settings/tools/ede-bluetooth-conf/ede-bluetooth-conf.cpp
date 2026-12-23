// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-bluetooth-conf: the Bluetooth devices of EDE (a front end of BlueZ).
 *
 * The radio, the devices known and nearby, pairing (with the questions BlueZ asks: passkeys,
 * PIN codes, permission), connecting and forgetting. While the window is open this program is
 * the pairing agent, so a device can also start the pairing from its side.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "BluetoothClient.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>

#include <memory>
#include <string>
#include <vector>

#include <edelib/ToolBar.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#define SETTLE_TIME 0.4   /* BlueZ announces one change with many signals */

static std::unique_ptr<sdbus::IConnection> bus;
static std::unique_ptr<edelib::SdbusFltk>  loop;
static std::unique_ptr<edblue::Client>     client;
static std::unique_ptr<edblue::Agent>      agent;
static edblue::Snapshot state;

static edelib::Window *win;
static Fl_Check_Button *power_switch, *visible_switch, *search_switch;
static Fl_Hold_Browser *list;
static Fl_Button *action_button, *forget_button;
static Fl_Box *message_box;

static std::vector<std::string> keys; /* device path of each line of the list */
static std::string pairing;           /* path of the device being paired from here */
static bool enrolled;                 /* the agent is registered in the running BlueZ */
static bool searching;                /* this program asked for the search */
static std::string searched_adapter;

static void refresh();

static std::string subst(const char *fmt, const std::string &a, const std::string &b = std::string()) {
	char buf[512];
	snprintf(buf, sizeof(buf), fmt, a.c_str(), b.c_str());
	return buf;
}

/* a label reads "@x" as a symbol */
static std::string label_text(const std::string &text) {
	std::string out;
	for(char c : edblue::printable(text)) {
		out += c;
		if(c == '@') out += c;
	}
	return out;
}

static void say(const std::string &text) {
	message_box->copy_label(label_text(text).c_str());
	win->redraw();
}

static void refresh_cb(void *) { refresh(); }

static void schedule() {
	if(!Fl::has_timeout(refresh_cb)) Fl::add_timeout(SETTLE_TIME, refresh_cb);
}

static edblue::Client::Done report() {
	return [](const std::string &error) {
		if(!error.empty()) say(error);
		schedule();
	};
}

static std::string name_of(const std::string &path) {
	const edblue::Device *d = state.find(path);
	return d ? d->name : std::string(_("an unknown device"));
}

/* ---------------------------------------------------------------- questions of BlueZ */

/* one window at a time, never modal and never blocking: BlueZ can withdraw the question */
struct Prompt {
	Fl_Window *window = nullptr;
	Fl_Box *text = nullptr;
	Fl_Input *input = nullptr;
	edblue::Question question;
	edblue::Answer answer; /* empty once given, and for the codes that are only shown */
};
static Prompt prompt;

static void close_prompt() {
	if(!prompt.window) return;
	prompt.window->hide();
	Fl::delete_widget(prompt.window);
	prompt = Prompt{};
}

static void reply(bool accepted) {
	const edblue::Answer answer = std::move(prompt.answer);
	const std::string value = prompt.input ? prompt.input->value() : "";
	const std::string device = prompt.question.device;
	const bool only_shown = !answer;

	if(accepted && prompt.input) {
		const bool pin = prompt.question.kind == edblue::Question::Kind::Pin;
		if(pin ? !edblue::valid_pin(value) : !edblue::valid_passkey(value)) {
			prompt.answer = answer;
			say(pin ? _("A PIN has 1 to 16 characters.") : _("A passkey has 1 to 6 digits."));
			return;
		}
	}
	close_prompt();
	if(answer) answer(accepted, value);
	else if(only_shown && !accepted) client->cancel_pairing(device);
	loop->process();
}

static std::string question_text(const edblue::Question &q) {
	using Kind = edblue::Question::Kind;
	const std::string name = name_of(q.device);
	switch(q.kind) {
		case Kind::Confirm:
			return subst(_("Does %s show the passkey %s?"), name, q.code);
		case Kind::Pin:
			return subst(_("PIN of %s (often 0000 or 1234):"), name);
		case Kind::Passkey:
			return subst(_("Passkey shown by %s:"), name);
		case Kind::ShowPin:
		case Kind::ShowPasskey:
			return subst(_("Type %s on %s and press Enter."), q.code, name);
		case Kind::Authorize:
			return subst(_("Allow %s to connect to this computer?"), name);
	}
	return {};
}

static void ask(const edblue::Question &q, edblue::Answer answer) {
	using Kind = edblue::Question::Kind;
	const bool shown_only = q.kind == Kind::ShowPin || q.kind == Kind::ShowPasskey;

	/* BlueZ repeats a passkey while it is typed */
	if(prompt.window && shown_only && !prompt.answer && prompt.question.device == q.device) {
		prompt.text->copy_label(label_text(question_text(q)).c_str());
		prompt.window->redraw();
		return;
	}
	if(prompt.window) {
		if(prompt.answer) prompt.answer(false, {});
		close_prompt();
	}

	prompt.question = q;
	prompt.answer = std::move(answer);

	Fl_Group::current(nullptr);
	edelib::Window *w = new edelib::Window(380, 140, _("Bluetooth pairing"));
	prompt.window = w;
	prompt.text = new Fl_Box(10, 10, 360, 55);
	prompt.text->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	prompt.text->copy_label(label_text(question_text(q)).c_str());
	if(q.kind == Kind::Pin || q.kind == Kind::Passkey) prompt.input = new Fl_Input(10, 70, 360, 25);

	const bool yes_no = q.kind == Kind::Confirm || q.kind == Kind::Authorize;
	if(!shown_only) {
		Fl_Return_Button *ok = new Fl_Return_Button(170, 105, 95, 25,
			q.kind == Kind::Authorize ? _("Allow") : q.kind == Kind::Confirm ? _("Yes") : _("OK"));
		ok->callback([](Fl_Widget *, void *) { reply(true); });
	}
	Fl_Button *no = new Fl_Button(275, 105, 95, 25,
		q.kind == Kind::Authorize ? _("Deny") : yes_no ? _("No") : _("Cancel"));
	no->callback([](Fl_Widget *, void *) { reply(false); });
	w->end();
	w->callback([](Fl_Widget *, void *) { reply(false); });
	edelib::window_center_on_screen(w);
	w->show();
	if(prompt.input) prompt.input->take_focus();
}

/* ---------------------------------------------------------------- state */

static const edblue::Device *selected() {
	const int i = list->value();
	if(i < 1 || i > static_cast<int>(keys.size())) return nullptr;
	return state.find(keys[i - 1]);
}

static void update_buttons() {
	const edblue::Device *d = selected();
	if(d && d->paired) action_button->label(d->connected ? _("Disconnect") : _("Connect"));
	else if(d && d->path == pairing) action_button->label(_("Cancel"));
	else action_button->label(_("Pair"));

	/* one pairing at a time */
	if(d && state.adapter.powered && (d->paired || pairing.empty() || d->path == pairing))
		action_button->activate();
	else action_button->deactivate();
	if(d && d->paired) forget_button->activate();
	else forget_button->deactivate();
}

static std::string line_of(const edblue::Device &d) {
	std::string state_text = d.path == pairing ? _("Pairing...")
	                       : d.connected       ? _("Connected")
	                       : d.paired          ? _("Paired")
	                                           : _("Nearby");
	std::string name = d.name;
	for(char &c : name)
		if(c == '\t') c = ' ';
	std::string line = name + "\t" + state_text + "\t";
	if(d.battery >= 0) line += std::to_string(d.battery) + "%";
	return line;
}

static void fill_list() {
	const std::string keep = selected() ? selected()->path : std::string();
	const int top = list->topline();

	keys.clear();
	list->clear();
	for(const edblue::Device &d : state.devices) {
		/* strangers that do not even say their name are noise */
		if(!d.paired && !d.named) continue;
		list->add(line_of(d).c_str());
		keys.push_back(d.path);
		if(d.path == keep) list->value(static_cast<int>(keys.size()));
	}
	if(top > 1 && top <= list->size()) list->topline(top);
}

/* the search runs while the box is ticked and there is a powered adapter */
static void follow_search() {
	const bool wanted = search_switch->value() && state.has_adapter && state.adapter.powered;
	if(searching && (!wanted || searched_adapter != state.adapter.path)) {
		/* a radio that was turned off has forgotten the search already */
		if(state.adapter.powered && searched_adapter == state.adapter.path)
			client->stop_discovery(searched_adapter, [](const std::string &) {});
		searching = false;
	}
	if(wanted && !searching) {
		searching = true;
		searched_adapter = state.adapter.path;
		client->start_discovery(state.adapter.path, report());
	}
}

static void set_active(Fl_Widget *w, bool on) {
	if(on) w->activate();
	else w->deactivate();
}

static void refresh() {
	const bool was_running = state.running;
	const bool had_adapter = state.has_adapter;
	state = client->read();
	loop->process(); /* the blocking call of read() may have queued signals */

	if(!state.running) {
		enrolled = searching = false;
		pairing.clear();
		close_prompt();
	} else if(!enrolled) {
		enrolled = agent->enroll();
		loop->process();
	}

	power_switch->value(state.adapter.powered);
	visible_switch->value(state.adapter.discoverable);
	set_active(power_switch, state.has_adapter);
	set_active(visible_switch, state.adapter.powered);
	set_active(search_switch, state.adapter.powered);
	follow_search();
	fill_list();
	update_buttons();

	if(!state.running) say(_("Bluetooth is not available: BlueZ is not running."));
	else if(!state.has_adapter) say(_("There is no Bluetooth adapter."));
	else if(!was_running || !had_adapter) say("");
}

/* ---------------------------------------------------------------- callbacks */

static void pair_done(const std::string &device, const std::string &error) {
	if(pairing == device) pairing.clear();
	if(prompt.window && prompt.question.device == device) close_prompt();
	say(error.empty() ? subst(_("%s is paired."), name_of(device))
	                  : subst(_("%s: %s"), name_of(device), error));
	schedule();
}

static void action_cb(Fl_Widget *, void *) {
	const edblue::Device *d = selected();
	if(!d || !action_button->active()) return;
	const std::string path = d->path, name = d->name;

	if(d->connected) {
		client->disconnect(path, report());
	} else if(d->paired) {
		say(subst(_("Connecting to %s..."), name));
		client->connect(path, [path](const std::string &error) {
			say(error.empty() ? std::string() : subst(_("%s: %s"), name_of(path), error));
			schedule();
		});
	} else if(pairing == path) {
		client->cancel_pairing(path);
	} else {
		pairing = path;
		say(subst(_("Pairing with %s..."), name));
		client->pair(path, [path](const std::string &error) { pair_done(path, error); });
		fill_list();
		update_buttons();
	}
	loop->process();
}

static void forget_cb(Fl_Widget *, void *) {
	const edblue::Device *d = selected();
	if(!d) return;
	const std::string path = d->path, adapter = d->adapter, name = d->name;
	if(edelib::ask(_("Forget the device %s?"), name.c_str()))
		client->remove(adapter, path, report());
}

static void list_cb(Fl_Widget *, void *) {
	update_buttons();
	if(Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE && Fl::event() == FL_RELEASE) {
		Fl::event_clicks(0);
		action_cb(nullptr, nullptr);
	}
}

static void close_cb(Fl_Widget *, void *) {
	if(prompt.window) reply(false);
	win->hide();
}

static void another_instance(int, const char *const *, void *) { win->show(); }

static void make_window() {
	static const int columns[] = {260, 110, 0};

	win = new edelib::Window(480, 400, _("Bluetooth"));
	power_switch = new Fl_Check_Button(10, 8, 200, 25, _("Bluetooth enabled"));
	power_switch->callback([](Fl_Widget *, void *) {
		say("");
		client->set_powered(state.adapter.path, power_switch->value(), report());
	});
	visible_switch = new Fl_Check_Button(220, 8, 250, 25, _("Visible to other devices"));
	visible_switch->callback([](Fl_Widget *, void *) {
		client->set_discoverable(state.adapter.path, visible_switch->value(), report());
	});
	search_switch = new Fl_Check_Button(10, 33, 250, 25, _("Search for devices"));
	search_switch->value(1);
	search_switch->callback([](Fl_Widget *, void *) { follow_search(); });

	list = new Fl_Hold_Browser(10, 63, 460, 242);
	list->column_widths(columns);
	list->column_char('\t');
	list->format_char(0); /* names of devices are shown as they are */
	list->callback(list_cb);
	list->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);

	action_button = new Fl_Button(10, 312, 120, 25, _("Pair"));
	edelib::button_icon(action_button, "network-connect");
	action_button->callback(action_cb);
	forget_button = new Fl_Button(140, 312, 120, 25, _("Forget"));
	edelib::button_icon(forget_button, "edit-delete");
	forget_button->callback(forget_cb);

	message_box = new Fl_Box(10, 340, 460, 25);
	message_box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
	Fl_Button *close = new Fl_Button(375, 367, 95, 25, _("Close"));
	close->callback(close_cb);
	win->end();
	win->resizable(list);
	win->size_range(480, 400);
	win->callback(close_cb);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-bluetooth-conf");

	if(!edelib::single_instance("ede-bluetooth-conf", argc, argv))
		return 0;

	if(argc != 1) {
		printf("%s\n", _("Usage: ede-bluetooth-conf"));
		return 1;
	}

	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<edblue::Client>(*bus);
		using Asked = std::pair<edblue::Question, edblue::Answer>;
		agent = std::make_unique<edblue::Agent>(*bus,
			[](const edblue::Question &q, edblue::Answer a) {
				/* we are inside a D-Bus handler: the window is made afterwards */
				Fl::add_timeout(0, [](void *p) {
					const std::unique_ptr<Asked> asked(static_cast<Asked *>(p));
					ask(asked->first, std::move(asked->second));
				}, std::make_unique<Asked>(q, std::move(a)).release());
			},
			[]() { Fl::add_timeout(0, [](void *) { close_prompt(); }); });
	} catch(const sdbus::Error &e) {
		edelib::alert(_("The system D-Bus is not reachable: %s"), e.getMessage().c_str());
		return 1;
	}

	make_window();
	loop = std::make_unique<edelib::SdbusFltk>(*bus);
	client->on_changed(schedule);
	edelib::single_instance_callback(another_instance);
	edelib::window_center_on_screen(win);
	win->show();
	refresh();
	return Fl::run();
}
