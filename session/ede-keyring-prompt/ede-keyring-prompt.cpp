// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// ede-keyring-prompt: the "system prompter" of the EDE session. gnome-keyring (and pinentry-gnome3)
// ask it over D-Bus for the password of a keyring; libgcr speaks that protocol and encrypts the
// answer, this program only draws the dialog. GLib's loop is the main one; FLTK is served from a
// timeout.
// gcr marks its API as unstable
#define GCR_API_SUBJECT_TO_CHANGE
#include <gcr/gcr.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

EDELIB_NS_USING(window_center_on_screen)

namespace {

constexpr const char *BUS_NAME = "org.gnome.keyring.SystemPrompter";
constexpr int WIDTH = 440;
constexpr int MARGIN = 15;
constexpr int TEXT_W = WIDTH - 2 * MARGIN;
constexpr int LABEL_W = 110;

// One prompt of a client: the properties are what it wants shown
struct Prompt {
	GObject parent;
	gchar *title, *message, *description, *warning, *choice_label, *caller_window, *continue_label, *cancel_label;
	gboolean password_new, choice_chosen;
	gint strength;
	gchar *password;  // the answer, in locked memory
	GTask *task;      // the question being asked
};
struct PromptClass {
	GObjectClass parent_class;
};

edelib::Window *window;
Fl_Box *message_box, *description_box, *warning_box;
Fl_Secret_Input *secret, *again;
Fl_Check_Button *choice;
Fl_Return_Button *accept_button;
Fl_Button *cancel_button;

Prompt *current;  // the prompt the window shows

void wipe(Fl_Secret_Input *input) {
	const int n = input->size();
	if (n > 0)
		input->replace(0, n, std::string(n, '\0').c_str(), n);
	input->value("");
}

void forget_password(Prompt *p) {
	gcr_secure_memory_free(p->password);
	p->password = nullptr;
}

// Ends the question being asked, if there is one
void answer(Prompt *p, bool accepted) {
	if (!p->task)
		return;
	GTask *task = p->task;
	p->task = nullptr;
	g_task_return_boolean(task, accepted);
	g_object_unref(task);
}

void hide() {
	wipe(secret);
	wipe(again);
	window->hide();
	Fl::check();
}

// The buttons of the client come with GTK mnemonics ("_Unlock")
std::string button_text(const char *text, const char *fallback) {
	if (!text || !*text)
		return fallback;
	std::string out;
	for (const char *c = text; *c; ++c) {
		if (*c == '_' && !*++c)
			break;
		if (*c == '@' || *c == '&')
			out += *c;
		out += *c;
	}
	return out;
}

// A text of the client as an FLTK label: '@' would start a symbol
std::string plain(const char *text) {
	std::string out;
	for (const char c : std::string_view(text ? text : "")) {
		if (c == '@')
			out += c;
		out += c;
	}
	return out;
}

// Gives `w` its label and the height it needs, at `y`; returns where the next one goes
int place(Fl_Widget *w, const std::string &text, int y, int indent = 0) {
	if (text.empty()) {
		w->hide();
		return y;
	}
	w->copy_label(text.c_str());
	fl_font(w->labelfont(), w->labelsize());
	int width = TEXT_W - indent, height = 0;
	fl_measure(w->label(), width, height, 0);
	height = std::max(height + 6, 24);
	w->resize(MARGIN, y, TEXT_W, height);
	w->show();
	return y + height + 6;
}

void layout(Prompt *p, bool wants_password) {
	int y = place(message_box, plain(p->message), MARGIN);
	y = place(description_box, plain(p->description), y);

	const int input_x = MARGIN + LABEL_W, input_w = WIDTH - MARGIN - input_x;
	if (wants_password) {
		secret->resize(input_x, y, input_w, 26);
		secret->show();
		y += 34;
	} else {
		secret->hide();
	}
	if (wants_password && p->password_new) {
		again->resize(input_x, y, input_w, 26);
		again->show();
		y += 34;
	} else {
		again->hide();
	}

	y = place(warning_box, plain(p->warning), y);
	y = place(choice, p->choice_label && *p->choice_label ? button_text(p->choice_label, "") : "", y, 24);
	choice->value(p->choice_chosen);

	y += 6;
	cancel_button->copy_label(button_text(p->cancel_label, _("Cancel")).c_str());
	accept_button->copy_label(button_text(p->continue_label, _("Continue")).c_str());
	fl_font(accept_button->labelfont(), accept_button->labelsize());
	const int accept_w = std::max(110, static_cast<int>(fl_width(accept_button->label())) + 45);
	const int cancel_w = std::max(100, static_cast<int>(fl_width(cancel_button->label())) + 30);
	accept_button->resize(WIDTH - MARGIN - accept_w, y, accept_w, 28);
	cancel_button->resize(accept_button->x() - 10 - cancel_w, y, cancel_w, 28);

	window->size(WIDTH, y + 28 + MARGIN);
	window->redraw();
}

// while the client checks the password nothing can be typed
void ready(bool on) {
	for (Fl_Widget *w : {static_cast<Fl_Widget *>(secret), static_cast<Fl_Widget *>(again),
	                     static_cast<Fl_Widget *>(choice), static_cast<Fl_Widget *>(accept_button)}) {
		if (on)
			w->activate();
		else
			w->deactivate();
	}
}

void ask(Prompt *p, bool wants_password, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data) {
	GTask *task = g_task_new(p, cancellable, callback, data);
	if (p->task || (current && current != p && current->task)) {
		g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_PENDING, "Another question is being asked");
		g_object_unref(task);
		return;
	}
	p->task = task;
	current = p;
	forget_password(p);
	wipe(secret);
	wipe(again);
	window->copy_label(p->title && *p->title ? p->title : _("Password required"));
	layout(p, wants_password);
	ready(true);
	if (!window->shown()) {
		window_center_on_screen(window);
		window->show();
	}
	if (wants_password)
		secret->take_focus();
	else
		accept_button->take_focus();
}

void accept_cb(Fl_Widget *, void *) {
	Prompt *p = current;
	if (!p || !p->task)
		return;
	if (secret->visible()) {
		if (again->visible() && std::strcmp(secret->value(), again->value()) != 0) {
			g_object_set(p, "warning", _("The passwords do not match"), nullptr);
			layout(p, true);
			wipe(again);
			again->take_focus();
			return;
		}
		p->password = gcr_secure_memory_strdup(secret->value());
		// gnome-keyring only asks whether the password is empty
		p->strength = *p->password ? 1 : 0;
		g_object_notify(G_OBJECT(p), "password-strength");
		wipe(secret);
		wipe(again);
	}
	if (p->choice_chosen != static_cast<gboolean>(choice->value())) {
		p->choice_chosen = choice->value();
		g_object_notify(G_OBJECT(p), "choice-chosen");
	}
	ready(false);
	answer(p, true);
}

void cancel_cb(Fl_Widget *, void *) {
	hide();
	if (current)
		answer(current, false);
}

void build_window() {
	window = new edelib::Window(WIDTH, 200);
	message_box = new Fl_Box(MARGIN, 0, TEXT_W, 24);
	message_box->labelfont(FL_HELVETICA_BOLD);
	description_box = new Fl_Box(MARGIN, 0, TEXT_W, 24);
	warning_box = new Fl_Box(MARGIN, 0, TEXT_W, 24);
	warning_box->labelcolor(FL_RED);
	for (Fl_Box *box : {message_box, description_box, warning_box})
		box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
	secret = new Fl_Secret_Input(MARGIN + LABEL_W, 0, 200, 26, _("Password:"));
	again = new Fl_Secret_Input(MARGIN + LABEL_W, 0, 200, 26, _("Confirm:"));
	choice = new Fl_Check_Button(MARGIN, 0, TEXT_W, 24);
	choice->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
	cancel_button = new Fl_Button(0, 0, 100, 28);
	cancel_button->callback(cancel_cb);
	accept_button = new Fl_Return_Button(0, 0, 110, 28);
	accept_button->callback(accept_cb);
	window->end();
	window->callback(cancel_cb);  // closing the window, and Escape
	window->set_modal();
}

// --- the GcrPrompt interface --------------------------------------------------------------------

enum {
	PROP_0,
	PROP_TITLE,
	PROP_MESSAGE,
	PROP_DESCRIPTION,
	PROP_WARNING,
	PROP_CHOICE_LABEL,
	PROP_CALLER_WINDOW,
	PROP_CONTINUE_LABEL,
	PROP_CANCEL_LABEL,
	PROP_PASSWORD_NEW,
	PROP_CHOICE_CHOSEN,
	PROP_PASSWORD_STRENGTH,
};
constexpr const char *PROPERTIES[] = {nullptr,          "title",          "message",       "description",
                                      "warning",        "choice-label",   "caller-window", "continue-label",
                                      "cancel-label",   "password-new",   "choice-chosen", "password-strength"};

gchar **text_property(Prompt *p, guint id) {
	gchar **const texts[] = {&p->title,        &p->message,       &p->description,    &p->warning,
	                         &p->choice_label, &p->caller_window, &p->continue_label, &p->cancel_label};
	return id >= PROP_TITLE && id <= PROP_CANCEL_LABEL ? texts[id - PROP_TITLE] : nullptr;
}

void set_property(GObject *object, guint id, const GValue *value, GParamSpec *spec) {
	Prompt *p = reinterpret_cast<Prompt *>(object);
	if (gchar **text = text_property(p, id)) {
		g_free(*text);
		*text = g_value_dup_string(value);
	} else if (id == PROP_PASSWORD_NEW) {
		p->password_new = g_value_get_boolean(value);
	} else if (id == PROP_CHOICE_CHOSEN) {
		p->choice_chosen = g_value_get_boolean(value);
	} else {
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
		return;
	}
	g_object_notify_by_pspec(object, spec);
}

void get_property(GObject *object, guint id, GValue *value, GParamSpec *spec) {
	Prompt *p = reinterpret_cast<Prompt *>(object);
	if (gchar **text = text_property(p, id))
		g_value_set_string(value, *text);
	else if (id == PROP_PASSWORD_NEW)
		g_value_set_boolean(value, p->password_new);
	else if (id == PROP_CHOICE_CHOSEN)
		g_value_set_boolean(value, p->choice_chosen);
	else if (id == PROP_PASSWORD_STRENGTH)
		g_value_set_int(value, p->strength);
	else
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
}

void password_async(GcrPrompt *prompt, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data) {
	ask(reinterpret_cast<Prompt *>(prompt), true, cancellable, callback, data);
}

const gchar *password_finish(GcrPrompt *prompt, GAsyncResult *result, GError **error) {
	const bool accepted = g_task_propagate_boolean(G_TASK(result), error);
	return accepted ? reinterpret_cast<Prompt *>(prompt)->password : nullptr;
}

void confirm_async(GcrPrompt *prompt, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data) {
	ask(reinterpret_cast<Prompt *>(prompt), false, cancellable, callback, data);
}

GcrPromptReply confirm_finish(GcrPrompt *, GAsyncResult *result, GError **error) {
	return g_task_propagate_boolean(G_TASK(result), error) ? GCR_PROMPT_REPLY_CONTINUE : GCR_PROMPT_REPLY_CANCEL;
}

// the client is done, or gone
void close_prompt(GcrPrompt *prompt) {
	Prompt *p = reinterpret_cast<Prompt *>(prompt);
	if (current == p) {
		current = nullptr;
		hide();
	}
	answer(p, false);
}

void prompt_iface_init(gpointer iface, gpointer) {
	GcrPromptInterface *i = static_cast<GcrPromptInterface *>(iface);
	i->prompt_password_async = password_async;
	i->prompt_password_finish = password_finish;
	i->prompt_confirm_async = confirm_async;
	i->prompt_confirm_finish = confirm_finish;
	i->prompt_close = close_prompt;
}

GObjectClass *parent_class;

void finalize(GObject *object) {
	Prompt *p = reinterpret_cast<Prompt *>(object);
	if (current == p)
		current = nullptr;
	forget_password(p);
	for (guint id = PROP_TITLE; id <= PROP_CANCEL_LABEL; ++id)
		g_free(*text_property(p, id));
	parent_class->finalize(object);
}

void prompt_class_init(gpointer klass, gpointer) {
	GObjectClass *c = G_OBJECT_CLASS(klass);
	parent_class = G_OBJECT_CLASS(g_type_class_peek_parent(klass));
	c->set_property = set_property;
	c->get_property = get_property;
	c->finalize = finalize;
	for (guint id = PROP_TITLE; id <= PROP_PASSWORD_STRENGTH; ++id)
		g_object_class_override_property(c, id, PROPERTIES[id]);
}

GType prompt_type() {
	const GType type = g_type_register_static_simple(G_TYPE_OBJECT, "EdeKeyringPrompt", sizeof(PromptClass),
	                                                 prompt_class_init, sizeof(Prompt), nullptr,
	                                                 static_cast<GTypeFlags>(0));
	const GInterfaceInfo info = {prompt_iface_init, nullptr, nullptr};
	g_type_add_interface_static(type, GCR_TYPE_PROMPT, &info);
	return type;
}

// --- the service --------------------------------------------------------------------------------

struct Service {
	GcrSystemPrompter *prompter;
	GMainLoop *loop;
	int status;
};

void on_bus(GDBusConnection *connection, const gchar *, gpointer data) {
	gcr_system_prompter_register(static_cast<Service *>(data)->prompter, connection);
}

// no session bus, or another prompter has the name and keeps it
void on_name_lost(GDBusConnection *, const gchar *name, gpointer data) {
	Service *service = static_cast<Service *>(data);
	g_printerr(_("ede-keyring-prompt: cannot be the password prompter (%s)\n"), name);
	service->status = 1;
	g_main_loop_quit(service->loop);
}

// FLTK from GLib's loop: often while the dialog is shown, now and then otherwise, so that the
// connection to the compositor is always answered
gboolean pump(gpointer) {
	Fl::check();
	g_timeout_add(window->shown() ? 20 : 500, pump, nullptr);
	return G_SOURCE_REMOVE;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-keyring-prompt");
	build_window();

	Service service{gcr_system_prompter_new(GCR_SYSTEM_PROMPTER_SINGLE, prompt_type()),
	                g_main_loop_new(nullptr, FALSE), 0};
	const guint owner = g_bus_own_name(
		G_BUS_TYPE_SESSION, BUS_NAME,
		static_cast<GBusNameOwnerFlags>(G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT | G_BUS_NAME_OWNER_FLAGS_REPLACE |
		                                G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE),
		on_bus, nullptr, on_name_lost, &service, nullptr);
	pump(nullptr);
	g_main_loop_run(service.loop);
	g_bus_unown_name(owner);
	return service.status;
}
