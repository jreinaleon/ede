// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-network-conf: the network connections of EDE (a front end of NetworkManager).
 *
 * Wi-Fi networks in range, saved connections (wired, Wi-Fi, VPN) and the state of the devices.
 * "--connect NAME" connects to a Wi-Fi network, asking for its password: the network applet of
 * the panel uses it.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "NetworkClient.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Tabs.H>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include <edelib/ToolBar.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

using ednet::Security;

#define SETTLE_TIME 0.4   /* NetworkManager announces one change with many signals */
#define SCAN_EVERY  15.0  /* seconds, while the window is open */
#define WAIT_SCAN   10    /* refreshes to wait for a network given with --connect */

static std::unique_ptr<sdbus::IConnection> bus;
static std::unique_ptr<edelib::SdbusFltk>  loop;
static std::unique_ptr<ednet::Client>      client;
static ednet::Snapshot state;

static edelib::Window *win;
static Fl_Tabs *tabs;
static Fl_Group *wifi_tab, *saved_tab, *status_tab;
static Fl_Check_Button *wifi_switch;
static Fl_Hold_Browser *wifi_list, *saved_list, *status_list;
static Fl_Button *connect_button, *forget_button, *hidden_button;
static Fl_Button *activate_button, *edit_button, *delete_button, *import_button;
static Fl_Box *message_box;

static std::vector<std::string> wifi_keys;  /* SSID of each line of wifi_list */
static std::vector<std::string> saved_keys; /* path of each line of saved_list */

/* an activation whose end is being waited for */
struct Pending {
	bool on = false;
	bool created = false; /* the profile was made for it: removed if it fails */
	bool seen = false;
	std::string name, connection;
	Security security = Security::Open;
};
static Pending pending;
static std::string wanted; /* --connect: the network still to be found */
static int wanted_tries;

static std::string shown(const std::string &s) { return ednet::printable(s); }

static std::string subst(const char *fmt, const std::string &a) {
	char buf[512];
	snprintf(buf, sizeof(buf), fmt, a.c_str());
	return buf;
}

/* a label reads "@x" as a symbol */
static std::string label_text(const std::string &text) {
	std::string out;
	for(char c : shown(text)) {
		out += c;
		if(c == '@') out += c;
	}
	return out;
}

static void say(const std::string &text) {
	message_box->copy_label(label_text(text).c_str());
	win->redraw();
}

static void refresh();
static void connect_to(const std::string &ssid);

static void refresh_cb(void *) { refresh(); }

static void schedule() {
	if(!Fl::has_timeout(refresh_cb)) Fl::add_timeout(SETTLE_TIME, refresh_cb);
}

static ednet::Client::Done report() {
	return [](const std::string &error) {
		if(!error.empty()) say(error);
		schedule();
	};
}

/* a modal window: runs until it is closed; the network keeps being read meanwhile */
static bool run_modal(Fl_Window *w, const bool &accepted) {
	w->set_modal();
	edelib::window_center_on_screen(w);
	w->show();
	while(w->shown()) Fl::wait();
	return accepted;
}

static void accept_cb(Fl_Widget *w, void *o) {
	*static_cast<bool *>(o) = true;
	w->window()->hide();
}

static void close_cb(Fl_Widget *w, void *) { w->window()->hide(); }

static void reveal_cb(Fl_Widget *w, void *o) {
	auto *input = static_cast<Fl_Secret_Input *>(o);
	input->type(static_cast<Fl_Check_Button *>(w)->value() ? FL_NORMAL_INPUT : FL_SECRET_INPUT);
	input->redraw();
}

static bool ask_password(const std::string &name, Security security, std::string &password) {
	bool accepted = false;
	Fl_Group::current(nullptr);
	edelib::Window w(360, 140, _("Wi-Fi password"));
	const std::string title = label_text(subst(_("Password of %s:"), name));
	Fl_Box text(10, 10, 340, 25, title.c_str());
	text.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
	Fl_Secret_Input input(10, 40, 340, 25);
	Fl_Check_Button reveal(10, 70, 340, 25, _("Show password"));
	reveal.callback(reveal_cb, &input);
	Fl_Return_Button ok(160, 105, 90, 25, _("Connect"));
	ok.callback(accept_cb, &accepted);
	Fl_Button cancel(260, 105, 90, 25, _("Cancel"));
	cancel.callback(close_cb);
	w.end();
	input.take_focus();

	for(;;) {
		accepted = false;
		if(!run_modal(&w, accepted)) return false;
		if(ednet::valid_password(input.value(), security)) break;
		edelib::alert(_("A password has 8 to 63 characters."));
	}
	password = input.value();
	return true;
}

/* ---------------------------------------------------------------- activation */

static void start_pending(const std::string &name, const std::string &connection, Security security,
                          bool created) {
	pending = Pending{true, created, false, name, connection, security};
	say(subst(_("Connecting to %s..."), shown(name)));
}

static ednet::Client::Done activation_reply() {
	return [](const std::string &error) {
		if(!error.empty()) {
			pending.on = false;
			say(error);
		}
		schedule();
	};
}

static void connect_with(const ednet::Settings &settings, const std::string &name, Security security,
                         const std::string &device, const std::string &ap) {
	start_pending(name, {}, security, true);
	client->connect_new(settings, device, ap,
		[](const std::string &error, const std::string &connection, const std::string &) {
			if(!error.empty()) {
				pending.on = false;
				say(error);
			} else {
				pending.connection = connection;
			}
			schedule();
		});
}

static void connect_to(const std::string &ssid) {
	const ednet::WifiNetwork *found = state.find_network(ssid);
	if(!found) return;
	const ednet::WifiNetwork n = *found; /* the password window lets the list be read again */

	if(!n.saved.empty()) {
		start_pending(ssid, n.saved, n.security, false);
		client->activate(n.saved, n.device, n.ap, activation_reply());
		return;
	}
	if(n.security == Security::Enterprise || n.security == Security::Wep) {
		edelib::alert("%s", _("This kind of network (802.1X or WEP) cannot be set up here. "
		                      "Set it up with nmtui; it is then listed here."));
		return;
	}
	std::string password;
	if((n.security == Security::Password || n.security == Security::Sae) &&
	   !ask_password(ssid, n.security, password))
		return;
	connect_with(ednet::wifi_settings(ssid, n.security, password, false), ssid, n.security, n.device,
	             n.ap);
}

/* the password of a saved network no longer works: ask, save and try again */
static void retry_password(const std::string &name, const std::string &connection, Security security) {
	std::string password;
	if(!ask_password(name, security, password)) return;
	ednet::Settings settings;
	if(!client->settings(connection, settings)) return;
	ednet::Edit edit = ednet::edit_from_settings(settings);
	edit.password = password;
	client->update(connection, edit, [name, connection, security](const std::string &error) {
		if(!error.empty()) {
			say(error);
			return;
		}
		start_pending(name, connection, security, false);
		client->activate(connection, {}, {}, activation_reply());
	});
}

static void check_pending() {
	if(!pending.on || pending.connection.empty()) return;
	const ednet::Saved *s = state.find_saved(pending.connection);
	if(s && !s->active.empty() && s->state <= ednet::ACTIVE_ACTIVATED) {
		pending.seen = true;
		if(s->state != ednet::ACTIVE_ACTIVATED) return;
		pending.on = false;
		say(subst(_("Connected to %s."), shown(pending.name)));
		return;
	}
	/* a saved profile may not be active yet when the first change arrives */
	if(!pending.seen && !pending.created) return;

	const Pending failed = pending;
	pending.on = false;
	say(subst(_("Could not connect to %s."), shown(failed.name)));
	const bool password = failed.security == Security::Password || failed.security == Security::Sae;
	if(failed.created) {
		/* a profile with a wrong password must not stay behind */
		client->remove(failed.connection, [failed, password](const std::string &error) {
			if(!error.empty()) say(error);
			/* ask again, once the list no longer shows the removed profile */
			else if(password) wanted = failed.name, wanted_tries = WAIT_SCAN;
			schedule();
		});
	} else if(password && s) {
		retry_password(failed.name, failed.connection, failed.security);
	}
}

/* ---------------------------------------------------------------- lists */

static const char *security_name(Security s) {
	switch(s) {
		case Security::Open:       return _("open");
		case Security::Owe:        return _("encrypted");
		case Security::Password:   return "WPA";
		case Security::Sae:        return "WPA3";
		case Security::Enterprise: return "802.1X";
		case Security::Wep:        return "WEP";
	}
	return "";
}

static const char *state_name(uint32_t s) {
	if(s == ednet::ACTIVE_ACTIVATED) return _("connected");
	if(s == ednet::ACTIVE_ACTIVATING) return _("connecting");
	return "";
}

static std::string type_name(const ednet::Saved &s) {
	if(s.is_wifi()) return "Wi-Fi";
	if(s.is_wired()) return _("Wired");
	if(s.is_vpn()) return "VPN";
	return shown(s.type);
}

static std::string key_of(const Fl_Hold_Browser *list, const std::vector<std::string> &keys) {
	const int i = list->value();
	return i > 0 && i <= (int)keys.size() ? keys[i - 1] : std::string();
}

static void fill(Fl_Hold_Browser *list, std::vector<std::string> &keys,
                 const std::vector<std::pair<std::string, std::string>> &lines) {
	const std::string selected = key_of(list, keys);
	const int top = list->vposition();
	list->clear();
	keys.clear();
	for(const auto &[key, text] : lines) {
		list->add(text.c_str());
		keys.push_back(key);
		if(!selected.empty() && key == selected) list->value((int)keys.size());
	}
	list->vposition(top);
}

static std::string device_state(uint32_t s) {
	if(s <= ednet::DEVICE_UNAVAILABLE) return _("unavailable");
	if(s == ednet::DEVICE_DISCONNECTED) return _("disconnected");
	if(s == ednet::DEVICE_ACTIVATED) return _("connected");
	return s < ednet::DEVICE_ACTIVATED ? _("connecting") : _("disconnected");
}

static void update_buttons() {
	const ednet::WifiNetwork *n = state.find_network(key_of(wifi_list, wifi_keys));
	connect_button->copy_label(n && !n->active.empty() ? _("Disconnect") : _("Connect"));
	n ? connect_button->activate() : connect_button->deactivate();
	n && !n->saved.empty() ? forget_button->activate() : forget_button->deactivate();
	state.has_wifi && state.wifi_enabled ? hidden_button->activate() : hidden_button->deactivate();

	const ednet::Saved *s = state.find_saved(key_of(saved_list, saved_keys));
	activate_button->copy_label(s && !s->active.empty() ? _("Disconnect") : _("Connect"));
	for(Fl_Button *b : {activate_button, edit_button, delete_button})
		s ? b->activate() : b->deactivate();
	state.running ? import_button->activate() : import_button->deactivate();
}

static void update_lists() {
	std::vector<std::pair<std::string, std::string>> lines;
	for(const ednet::WifiNetwork &n : state.networks)
		lines.push_back({n.ssid, shown(n.ssid) + "\t" + std::to_string(n.strength) + "%\t" +
		                             security_name(n.security) + "\t" +
		                             (n.active.empty() ? (n.saved.empty() ? "" : _("saved"))
		                                               : state_name(n.state))});
	fill(wifi_list, wifi_keys, lines);

	lines.clear();
	for(const ednet::Saved &s : state.saved)
		lines.push_back({s.path, s.id + "\t" + type_name(s) + "\t" + state_name(s.state)});
	fill(saved_list, saved_keys, lines);

	status_list->clear();
	for(const ednet::Device &d : state.devices) {
		const std::string kind = d.kind == ednet::DeviceKind::Wifi ? "Wi-Fi" : _("Wired");
		status_list->add((d.interface + " (" + kind + "): " + device_state(d.state)).c_str());
		if(!d.address.empty())
			status_list->add(("\t" + std::string(_("Address")) + ": " + shown(d.address)).c_str());
		if(!d.gateway.empty())
			status_list->add(("\t" + std::string(_("Gateway")) + ": " + shown(d.gateway)).c_str());
		for(const std::string &dns : d.dns) status_list->add(("\tDNS: " + shown(dns)).c_str());
	}

	wifi_switch->value(state.wifi_enabled);
	state.has_wifi && state.wifi_hardware_enabled ? wifi_switch->activate() : wifi_switch->deactivate();
	update_buttons();
}

static void refresh() {
	const bool was_running = state.running;
	state = client->read();
	loop->process();
	update_lists();

	if(!state.running) {
		pending.on = false;
		say(_("NetworkManager is not running."));
		return;
	}
	if(!was_running) say(state.has_wifi ? "" : _("This computer has no Wi-Fi device."));

	check_pending();
	if(!wanted.empty() && !pending.on) {
		if(state.find_network(wanted)) {
			const std::string ssid = wanted;
			wanted.clear();
			connect_to(ssid);
		} else if(--wanted_tries <= 0) {
			say(subst(_("The network %s is not in range."), shown(wanted)));
			wanted.clear();
		} else {
			Fl::add_timeout(1.0, refresh_cb);
		}
	}
}

static void scan_cb(void *) {
	if(state.wifi_enabled) client->scan(state);
	Fl::repeat_timeout(SCAN_EVERY, scan_cb);
}

/* ---------------------------------------------------------------- editing */

struct EditWindow {
	Fl_Choice *method;
	Fl_Input *address, *prefix, *gateway;

	static void method_cb(Fl_Widget *, void *o) { static_cast<EditWindow *>(o)->update(); }
	void update() {
		for(Fl_Input *i : {address, prefix, gateway})
			method->value() == 1 ? i->activate() : i->deactivate();
	}
};

static void edit_connection(const std::string &path) {
	ednet::Settings settings;
	if(!client->settings(path, settings)) return;
	const ednet::Edit old = ednet::edit_from_settings(settings);

	std::string key_mgmt;
	if(auto sec = settings.find("802-11-wireless-security"); sec != settings.end())
		if(auto k = sec->second.find("key-mgmt"); k != sec->second.end() &&
		   k->second.containsValueOfType<std::string>())
			key_mgmt = k->second.get<std::string>();
	const Security security = key_mgmt == "sae" ? Security::Sae : Security::Password;

	bool accepted = false;
	Fl_Group::current(nullptr);
	edelib::Window w(400, 330, _("Edit connection"));
	Fl_Input name(140, 10, 250, 25, _("Name"));
	Fl_Check_Button autoconnect(140, 40, 250, 25, _("Connect automatically"));
	EditWindow e;
	Fl_Choice method(140, 75, 250, 25, _("IPv4"));
	method.add(_("Automatic (DHCP)"));
	method.add(_("Manual"));
	Fl_Input address(140, 110, 250, 25, _("Address"));
	Fl_Input prefix(140, 140, 60, 25, _("Prefix length"));
	Fl_Input gateway(140, 170, 250, 25, _("Gateway"));
	Fl_Input dns(140, 200, 250, 25, _("DNS servers"));
	dns.tooltip(_("Addresses separated by spaces; empty: automatic"));
	Fl_Secret_Input password(140, 235, 250, 25, _("New password"));
	password.tooltip(_("Empty: the password does not change"));
	Fl_Return_Button ok(200, 295, 90, 25, _("Save"));
	ok.callback(accept_cb, &accepted);
	Fl_Button cancel(300, 295, 90, 25, _("Cancel"));
	cancel.callback(close_cb);
	w.end();

	name.value(old.id.c_str());
	autoconnect.value(old.autoconnect);
	method.value(old.manual ? 1 : 0);
	address.value(old.address.c_str());
	prefix.value(std::to_string(old.prefix).c_str());
	gateway.value(old.gateway.c_str());
	std::string list;
	for(const std::string &d : old.dns) list += (list.empty() ? "" : " ") + d;
	dns.value(list.c_str());
	if(key_mgmt != "wpa-psk" && key_mgmt != "sae") password.deactivate();
	e = {&method, &address, &prefix, &gateway};
	method.callback(EditWindow::method_cb, &e);
	e.update();

	for(;;) {
		accepted = false;
		if(!run_modal(&w, accepted)) return;

		ednet::Edit edit;
		edit.id = name.value();
		edit.autoconnect = autoconnect.value();
		edit.manual = method.value() == 1;
		edit.address = address.value();
		edit.prefix = static_cast<unsigned>(strtoul(prefix.value(), nullptr, 10));
		edit.gateway = gateway.value();
		std::istringstream words(dns.value());
		for(std::string d; words >> d;) edit.dns.push_back(d);
		edit.password = password.value();

		const std::string bad = ednet::invalid_field(edit, security);
		if(edit.id.empty()) edelib::alert("%s", _("The connection needs a name."));
		else if(bad == "address") edelib::alert("%s", _("The address is not valid."));
		else if(bad == "prefix") edelib::alert("%s", _("The prefix length goes from 1 to 32."));
		else if(bad == "gateway") edelib::alert("%s", _("The gateway is not valid."));
		else if(bad == "dns") edelib::alert("%s", _("A DNS server address is not valid."));
		else if(bad == "password") edelib::alert("%s", _("A password has 8 to 63 characters."));
		else {
			client->update(path, edit, [](const std::string &error) {
				say(error.empty() ? _("Saved. It applies the next time it connects.") : error);
				schedule();
			});
			return;
		}
	}
}

static void hidden_network() {
	bool accepted = false;
	Fl_Group::current(nullptr);
	edelib::Window w(360, 150, _("Hidden network"));
	Fl_Input name(120, 10, 230, 25, _("Name"));
	Fl_Choice kind(120, 45, 230, 25, _("Security"));
	kind.add(_("None"));
	kind.add("WPA / WPA2");
	kind.add("WPA3");
	kind.value(1);
	Fl_Return_Button ok(160, 110, 90, 25, _("Connect"));
	ok.callback(accept_cb, &accepted);
	Fl_Button cancel(260, 110, 90, 25, _("Cancel"));
	cancel.callback(close_cb);
	w.end();
	if(!run_modal(&w, accepted) || !*name.value()) return;

	const std::string ssid = name.value();
	if(ssid.size() > 32) {
		edelib::alert("%s", _("A network name has at most 32 bytes."));
		return;
	}
	const Security security = kind.value() == 0 ? Security::Open
	                        : kind.value() == 2 ? Security::Sae : Security::Password;
	std::string password;
	if(security != Security::Open && !ask_password(ssid, security, password)) return;

	for(const ednet::Device &d : state.devices)
		if(d.kind == ednet::DeviceKind::Wifi) {
			connect_with(ednet::wifi_settings(ssid, security, password, true), ssid, security, d.path, {});
			return;
		}
}

/* ---------------------------------------------------------------- VPN files */

/* nmcli reads the file formats of the VPN programs; it runs without a shell */
struct Import {
	pid_t pid = -1;
	int fd = -1;
	std::string output;
};
static Import import;

static void import_output(int fd, void *) {
	char buf[512];
	const ssize_t n = read(fd, buf, sizeof(buf));
	if(n > 0) {
		if(import.output.size() < 4096) import.output.append(buf, n);
		return;
	}
	if(n < 0 && (errno == EAGAIN || errno == EINTR)) return;
	Fl::remove_fd(fd);
	close(fd);
	int status = 0;
	waitpid(import.pid, &status, 0);
	import.pid = -1;
	const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
	if(ok) say(_("The VPN connection was imported."));
	else if(WIFEXITED(status) && WEXITSTATUS(status) == 127) say(_("Importing needs nmcli, which was not found."));
	else say(import.output);
	schedule();
}

static void import_vpn() {
	if(import.pid > 0) return;
	const char *file = fl_file_chooser(_("Import a VPN connection"),
	                                   _("VPN files (*.{conf,ovpn})"), nullptr);
	if(!file) return;
	const std::string path = file;
	const bool openvpn = path.size() > 5 && path.compare(path.size() - 5, 5, ".ovpn") == 0;
	const char *type = openvpn ? "openvpn" : "wireguard";

	int fds[2];
	if(pipe2(fds, O_CLOEXEC) != 0) return;
	const pid_t pid = fork();
	if(pid == 0) {
		dup2(fds[1], 1);
		dup2(fds[1], 2);
		execlp("nmcli", "nmcli", "connection", "import", "type", type, "file", path.c_str(), (char *)nullptr);
		_exit(127);
	}
	close(fds[1]);
	if(pid < 0) {
		close(fds[0]);
		return;
	}
	import = Import{pid, fds[0], {}};
	Fl::add_fd(import.fd, FL_READ, import_output);
}

/* ---------------------------------------------------------------- callbacks */

static void connect_cb(Fl_Widget *, void *) {
	const ednet::WifiNetwork *n = state.find_network(key_of(wifi_list, wifi_keys));
	if(!n) return;
	if(n->active.empty()) {
		connect_to(std::string(n->ssid));
	} else {
		pending.on = false;
		client->deactivate(n->active, report());
	}
}

static void forget_cb(Fl_Widget *, void *) {
	const ednet::WifiNetwork *n = state.find_network(key_of(wifi_list, wifi_keys));
	if(!n || n->saved.empty()) return;
	const std::string saved = n->saved;
	if(edelib::ask(_("Forget the network %s and its password?"), shown(n->ssid).c_str()))
		client->remove(saved, report());
}

static void activate_cb(Fl_Widget *, void *) {
	const ednet::Saved *s = state.find_saved(key_of(saved_list, saved_keys));
	if(!s) return;
	if(!s->active.empty()) {
		pending.on = false;
		client->deactivate(s->active, report());
	} else {
		/* no password window here: a VPN that needs one says so */
		start_pending(s->id, s->path, Security::Open, false);
		client->activate(s->path, {}, {}, activation_reply());
	}
}

static void delete_cb(Fl_Widget *, void *) {
	const ednet::Saved *s = state.find_saved(key_of(saved_list, saved_keys));
	if(!s) return;
	const std::string path = s->path;
	if(edelib::ask(_("Delete the connection %s?"), s->id.c_str()))
		client->remove(path, report());
}

static void edit_cb(Fl_Widget *, void *) {
	const std::string path = key_of(saved_list, saved_keys);
	if(!path.empty()) edit_connection(path);
}

static void select_cb(Fl_Widget *w, void *) {
	update_buttons();
	if(Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE && Fl::event() == FL_RELEASE) {
		Fl::event_clicks(0);
		if(w == wifi_list) connect_cb(w, nullptr);
		else if(w == saved_list) edit_cb(w, nullptr);
	}
}

static void another_instance(int argc, const char *const *argv, void *) {
	win->show();
	if(argc > 2 && strcmp(argv[1], "--connect") == 0) {
		tabs->value(wifi_tab);
		wanted = argv[2];
		wanted_tries = WAIT_SCAN;
		schedule();
	}
}

static Fl_Button *button(int x, const char *label, Fl_Callback *cb) {
	Fl_Button *b = new Fl_Button(x, 305, 110, 25, label);
	b->callback(cb);
	return b;
}

static void make_window() {
	static const int wifi_columns[] = {200, 55, 85, 0};
	static const int saved_columns[] = {250, 100, 0};
	static const int status_columns[] = {20, 0};

	win = new edelib::Window(480, 420, _("Network"));
	tabs = new Fl_Tabs(5, 5, 470, 335);

	wifi_tab = new Fl_Group(5, 30, 470, 310, _("Wi-Fi"));
	wifi_switch = new Fl_Check_Button(15, 37, 200, 25, _("Wi-Fi enabled"));
	wifi_switch->callback([](Fl_Widget *, void *) {
		client->set_wifi_enabled(wifi_switch->value(), report());
	});
	wifi_list = new Fl_Hold_Browser(15, 65, 450, 232);
	wifi_list->column_widths(wifi_columns);
	connect_button = button(15, _("Connect"), connect_cb);
	edelib::button_icon(connect_button, "network-connect");
	forget_button = button(135, _("Forget"), forget_cb);
	edelib::button_icon(forget_button, "edit-delete");
	hidden_button = new Fl_Button(315, 305, 150, 25, _("Hidden network..."));
	edelib::button_icon(hidden_button, "list-add");
	hidden_button->callback([](Fl_Widget *, void *) { hidden_network(); });
	wifi_tab->resizable(wifi_list);
	wifi_tab->end();

	saved_tab = new Fl_Group(5, 30, 470, 310, _("Connections"));
	saved_list = new Fl_Hold_Browser(15, 40, 450, 257);
	saved_list->column_widths(saved_columns);
	activate_button = button(15, _("Connect"), activate_cb);
	edelib::button_icon(activate_button, "network-connect");
	edit_button = button(135, _("Edit..."), edit_cb);
	edelib::button_icon(edit_button, "document-edit");
	delete_button = button(255, _("Delete"), delete_cb);
	edelib::button_icon(delete_button, "edit-delete");
	import_button = new Fl_Button(375, 305, 90, 25, _("Import VPN..."));
	edelib::button_icon(import_button, "document-import");
	import_button->callback([](Fl_Widget *, void *) { import_vpn(); });
	saved_tab->resizable(saved_list);
	saved_tab->end();

	status_tab = new Fl_Group(5, 30, 470, 310, _("Status"));
	status_list = new Fl_Hold_Browser(15, 40, 450, 290);
	status_list->column_widths(status_columns);
	status_tab->resizable(status_list);
	status_tab->end();
	tabs->end();

	for(Fl_Hold_Browser *b : {wifi_list, saved_list, status_list}) {
		b->column_char('\t');
		b->format_char(0); /* names of networks are shown as they are */
	}
	for(Fl_Hold_Browser *b : {wifi_list, saved_list}) {
		b->callback(select_cb);
		b->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);
	}

	message_box = new Fl_Box(10, 343, 460, 44);
	/* messages of NetworkManager can be long */
	message_box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
	Fl_Button *close = new Fl_Button(385, 390, 90, 25, _("Close"));
	close->callback(close_cb);
	win->end();
	win->resizable(tabs);
	win->size_range(480, 420);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-network-conf");

	if(!edelib::single_instance("ede-network-conf", argc, argv))
		return 0;

	if(argc == 3 && strcmp(argv[1], "--connect") == 0) {
		wanted = argv[2];
		wanted_tries = WAIT_SCAN;
	} else if(argc != 1) {
		printf("%s\n", _("Usage: ede-network-conf [--connect NETWORK]"));
		return 1;
	}

	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<ednet::Client>(*bus);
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
	if(state.wifi_enabled) client->scan(state);
	Fl::add_timeout(SCAN_EVERY, scan_cb);
	return Fl::run();
}
