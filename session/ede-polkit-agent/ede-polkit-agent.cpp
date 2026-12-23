// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// ede-polkit-agent: the authentication agent of the EDE session. polkit asks it for the
// password of an administrator; libpolkit-agent checks it (this program never does).
// GLib's loop is the main one; FLTK is served from a timeout.
#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE

#include <polkit/polkit.h>
#include <polkitagent/polkitagent.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>

#include <edelib/Ede.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <pwd.h>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

EDELIB_NS_USING(window_center_on_screen)

namespace {

constexpr int MAX_TRIES = 3;

struct GUnref {
	void operator()(gpointer object) const { g_object_unref(object); }
};
template <class T> using GPtr = std::unique_ptr<T, GUnref>;

// The request being answered: one at a time
struct Request {
	GPtr<GTask> task;
	std::string cookie;
	std::vector<GPtr<PolkitIdentity>> identities;
	GPtr<PolkitAgentSession> session;
	GCancellable *cancellable = nullptr;
	gulong cancel_id = 0;
	std::string answer;   // typed before polkit asks for it
	bool waiting = false; // the helper asked and nothing was typed yet
	int tries = 0;

	~Request() { forget_answer(); }

	void forget_answer() {
		if (!answer.empty())
			explicit_bzero(answer.data(), answer.size());
		answer.clear();
	}
};

std::unique_ptr<Request> request;

edelib::Window *window;
Fl_Box *what, *status;
Fl_Choice *who;
Fl_Secret_Input *secret;
Fl_Button *accept_button;

void start_session();

void wipe_secret() {
	const int n = secret->size();
	if (n > 0)
		secret->replace(0, n, std::string(n, '\0').c_str(), n);
	secret->value("");
}

void say(const char *text) {
	status->copy_label(text);
	window->redraw();
}

void ready(bool on) {
	if (on) {
		accept_button->activate();
		secret->activate();
		secret->take_focus();
	} else {
		accept_button->deactivate();
		secret->deactivate();
	}
}

void drop_session() {
	if (!request->session)
		return;
	g_signal_handlers_disconnect_by_data(request->session.get(), request.get());
	request->session.reset();
}

// Ends the request; `error` is null when the user authenticated
void finish(GError *error) {
	if (!request)
		return;
	if (request->session)
		polkit_agent_session_cancel(request->session.get());
	drop_session();
	const std::unique_ptr<Request> r = std::move(request);
	if (r->cancel_id)
		g_signal_handler_disconnect(r->cancellable, r->cancel_id);
	wipe_secret();
	window->hide();
	Fl::check();
	if (error)
		g_task_return_error(r->task.get(), error);
	else
		g_task_return_boolean(r->task.get(), TRUE);
}

void dismiss() {
	finish(g_error_new_literal(POLKIT_ERROR, POLKIT_ERROR_CANCELLED, "Dismissed by the user"));
}

void respond() {
	polkit_agent_session_response(request->session.get(), request->answer.c_str());
	request->forget_answer();
	request->waiting = false;
}

void on_request(PolkitAgentSession *, const char *, gboolean, gpointer) {
	if (request->answer.empty()) {
		request->waiting = true;
		ready(true);
	} else {
		respond();
	}
}

void on_message(PolkitAgentSession *, const char *text, gpointer) {
	say(text);
}

void on_completed(PolkitAgentSession *, gboolean gained, gpointer) {
	if (gained)
		return finish(nullptr);
	drop_session();
	if (++request->tries >= MAX_TRIES)
		return finish(g_error_new_literal(POLKIT_ERROR, POLKIT_ERROR_FAILED, "Authentication failed"));
	say(_("Wrong password"));
	ready(true);
}

// A session checks one password; it is started when the user sends it
void start_session() {
	int i = who->value();
	if (i < 0 || i >= static_cast<int>(request->identities.size()))
		i = 0;
	request->session.reset(polkit_agent_session_new(request->identities[i].get(), request->cookie.c_str()));
	PolkitAgentSession *session = request->session.get();
	g_signal_connect(session, "request", G_CALLBACK(on_request), request.get());
	g_signal_connect(session, "show-error", G_CALLBACK(on_message), request.get());
	g_signal_connect(session, "show-info", G_CALLBACK(on_message), request.get());
	g_signal_connect(session, "completed", G_CALLBACK(on_completed), request.get());
	polkit_agent_session_initiate(session);
}

void accept_cb(Fl_Widget *, void *) {
	if (!request)
		return;
	request->answer = secret->value();
	wipe_secret();
	say("");
	ready(false);
	if (!request->session)
		start_session();
	else if (request->waiting)
		respond();
}

void cancel_cb(Fl_Widget *, void *) {
	dismiss();
}

void build_window() {
	window = new edelib::Window(420, 210, _("Authentication"));
	what = new Fl_Box(15, 10, 390, 60);
	what->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
	who = new Fl_Choice(120, 78, 285, 26, _("User:"));
	secret = new Fl_Secret_Input(120, 110, 285, 26, _("Password:"));
	status = new Fl_Box(15, 140, 390, 22);
	status->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
	status->labelcolor(FL_RED);
	Fl_Button *cancel = new Fl_Button(185, 170, 100, 28, _("Cancel"));
	cancel->callback(cancel_cb);
	accept_button = new Fl_Return_Button(295, 170, 110, 28, _("Accept"));
	accept_button->callback(accept_cb);
	window->end();
	window->callback(cancel_cb);  // closing the window, and Escape
	window->set_modal();
}

// the administrators polkit offers; the current user is chosen if it is one of them
void fill_identities(GList *identities) {
	who->clear();
	int mine = 0;
	for (GList *l = identities; l; l = l->next) {
		if (!POLKIT_IS_UNIX_USER(l->data))
			continue;
		const uid_t uid = polkit_unix_user_get_uid(POLKIT_UNIX_USER(l->data));
		const passwd *p = getpwuid(uid);
		const std::string name = p ? p->pw_name : std::to_string(uid);
		if (uid == getuid())
			mine = static_cast<int>(request->identities.size());
		who->replace(who->add("x"), name.c_str());  // the name as it is, no menu syntax
		request->identities.emplace_back(POLKIT_IDENTITY(g_object_ref(l->data)));
	}
	if (!request->identities.empty())
		who->value(mine);
}

gboolean on_cancelled_idle(gpointer task) {
	if (request && request->task.get() == task)
		finish(g_error_new_literal(POLKIT_ERROR, POLKIT_ERROR_CANCELLED, "Cancelled by the caller"));
	g_object_unref(task);
	return G_SOURCE_REMOVE;
}

// not from inside the "cancelled" signal: the handler is disconnected when the request ends
void on_cancelled(GCancellable *, gpointer) {
	if (request)
		g_idle_add(on_cancelled_idle, g_object_ref(request->task.get()));
}

void initiate(PolkitAgentListener *listener, const gchar *, const gchar *message, const gchar *, PolkitDetails *,
              const gchar *cookie, GList *identities, GCancellable *cancellable, GAsyncReadyCallback callback,
              gpointer user_data) {
	GTask *task = g_task_new(listener, nullptr, callback, user_data);
	if (request) {
		g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_FAILED, "Another request is being answered");
		g_object_unref(task);
		return;
	}
	request = std::make_unique<Request>();
	request->task.reset(task);
	request->cookie = cookie;
	fill_identities(identities);
	if (request->identities.empty())
		return finish(g_error_new_literal(POLKIT_ERROR, POLKIT_ERROR_FAILED, "No user can authenticate"));
	if (cancellable) {
		request->cancellable = cancellable;
		request->cancel_id = g_signal_connect(cancellable, "cancelled", G_CALLBACK(on_cancelled), nullptr);
	}
	what->copy_label(message);
	say("");
	ready(true);
	window_center_on_screen(window);
	window->show();
	secret->take_focus();
}

gboolean initiate_finish(PolkitAgentListener *, GAsyncResult *result, GError **error) {
	return g_task_propagate_boolean(G_TASK(result), error);
}

// FLTK from GLib's loop: often while the dialog is shown, now and then otherwise, so that the
// connection to the compositor is always answered
gboolean pump(gpointer) {
	Fl::check();
	g_timeout_add(window->shown() ? 20 : 500, pump, nullptr);
	return G_SOURCE_REMOVE;
}

struct Listener {
	PolkitAgentListener parent;
};
struct ListenerClass {
	PolkitAgentListenerClass parent_class;
};

void listener_class_init(gpointer klass, gpointer) {
	PolkitAgentListenerClass *c = POLKIT_AGENT_LISTENER_CLASS(klass);
	c->initiate_authentication = initiate;
	c->initiate_authentication_finish = initiate_finish;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-polkit-agent");
	build_window();

	const GType type = g_type_register_static_simple(
		POLKIT_AGENT_TYPE_LISTENER, "EdePolkitListener", sizeof(ListenerClass), listener_class_init,
		sizeof(Listener), nullptr, static_cast<GTypeFlags>(0));
	PolkitAgentListener *listener = POLKIT_AGENT_LISTENER(g_object_new(type, nullptr));

	GError *error = nullptr;
	PolkitSubject *subject = polkit_unix_session_new_for_process_sync(getpid(), nullptr, &error);
	if (!subject || !polkit_agent_listener_register(listener, POLKIT_AGENT_REGISTER_FLAGS_NONE, subject,
	                                                "/org/ede/PolkitAgent", nullptr, &error)) {
		g_printerr(_("ede-polkit-agent: %s\n"), error ? error->message : _("no session"));
		return 1;
	}

	GMainLoop *loop = g_main_loop_new(nullptr, FALSE);
	pump(nullptr);
	g_main_loop_run(loop);
	return 0;
}
