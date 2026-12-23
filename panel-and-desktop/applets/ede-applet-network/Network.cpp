// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Network applet for ede-panel (NetworkManager).
 *
 * The icon shows the connection in use. A click opens a menu with the Wi-Fi switch, the
 * networks in range, the saved wired and VPN connections and the connections dialog
 * (ede-network-conf), which also asks for passwords. Without NetworkManager the applet takes
 * no room in the panel.
 */

#include "Applet.h"
#include "AppletHover.h"
#include "NetworkClient.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/fl_draw.H>

#include <memory>
#include <string>
#include <vector>

#include <edelib/IconLoader.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)

#define CONNECTIONS_PROGRAM "ede-network-conf"
#define MENU_NETWORKS 12     /* more do not fit a menu; the dialog lists them all */
#define SETTLE_TIME   0.4    /* NetworkManager announces one change with many signals */

/* text for a menu or a tooltip: FLTK reads '&' and a leading '@' as markup */
static std::string plain(const std::string &text) {
	std::string out;
	for(char c : ednet::printable(text)) {
		out += c;
		if(c == '&' || c == '@') out += c;
	}
	return out;
}

static std::string subst(const char *fmt, const std::string &a, int b = 0) {
	char buf[256];
	snprintf(buf, sizeof(buf), fmt, a.c_str(), b);
	return buf;
}

class Network : public Fl_Box {
private:
	enum class What { None, Wifi, Network, Saved, Dialog };
	struct Entry {
		What what = What::None;
		std::string label, key; /* key: SSID or saved connection path */
		int flags = 0;
	};

	std::unique_ptr<sdbus::IConnection> bus;
	std::unique_ptr<edelib::SdbusFltk>  loop;
	std::unique_ptr<ednet::Client>      client;
	ednet::Snapshot state;
	std::string tip;
	const char *icon_name = nullptr;
	std::string error;      /* last refusal of NetworkManager, shown in the tooltip */
	std::string connecting; /* SSID whose activation was started here */
	bool was_activating = false;
	bool menu_open = false;

	static void refresh_cb(void *o) { static_cast<Network *>(o)->refresh(); }

	void schedule() {
		if(!Fl::has_timeout(refresh_cb, this)) Fl::add_timeout(SETTLE_TIME, refresh_cb, this);
	}

	ednet::Client::Done report() {
		return [this](const std::string &e) {
			error = e;
			schedule();
		};
	}

	void refresh();
	void update_view();
	void watch_activation();
	void open_dialog(const std::string &ssid = std::string());
	void toggle_saved(const std::string &path);
	void toggle_network(const std::string &ssid);
	std::vector<Entry> entries() const;
	void menu();

public:
	Network();
	~Network() override { Fl::remove_timeout(refresh_cb, this); }
	int handle(int e) override;
	void draw() override {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

Network::Network() : Fl_Box(0, 0, 30, 25) {
	box(FL_FLAT_BOX);
	hide();

	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<ednet::Client>(*bus);
	} catch(const sdbus::Error &) {
		return; /* no system bus: nothing to show, ever */
	}

	client->on_changed([this]() { schedule(); });
	loop = std::make_unique<edelib::SdbusFltk>(*bus);
	refresh();
}

void Network::refresh() {
	if(!client) return;
	state = client->read();
	/* the blocking calls of read() may have queued signals */
	loop->process();

	/* hidden while NetworkManager is not there, and back when it starts */
	if(state.running != (visible() != 0)) {
		if(state.running) show();
		else hide();
		EDE_PANEL_APPLET_RELAYOUT(this);
		if(parent()) parent()->redraw();
	}
	if(!state.running) return;

	watch_activation();
	update_view();
}

/* a saved network that does not connect (changed password) is taken to the dialog */
void Network::watch_activation() {
	if(connecting.empty()) return;
	const ednet::WifiNetwork *n = state.find_network(connecting);
	if(n && !n->active.empty()) {
		was_activating = true;
		if(n->state == ednet::ACTIVE_ACTIVATED) connecting.clear();
		return;
	}
	if(!was_activating) return;
	const std::string ssid = connecting;
	connecting.clear();
	open_dialog(ssid);
}

void Network::update_view() {
	const char *icon = "network-offline";
	std::string text = _("Not connected");

	const ednet::WifiNetwork *wifi = nullptr;
	for(const ednet::WifiNetwork &n : state.networks)
		if(!n.active.empty()) { wifi = &n; break; }

	const ednet::Device *wired = nullptr;
	for(const ednet::Device &d : state.devices)
		if(d.kind == ednet::DeviceKind::Ethernet && d.state == ednet::DEVICE_ACTIVATED) { wired = &d; break; }

	const ednet::Saved *vpn = nullptr;
	for(const ednet::Saved &s : state.saved)
		if(s.is_vpn() && s.state == ednet::ACTIVE_ACTIVATED) { vpn = &s; break; }

	/* the default route decides which of a cable and a Wi-Fi is shown */
	if(wired && (!wifi || wired->active == state.primary)) {
		icon = "network-wired";
		text = _("Wired connection");
		if(!wired->address.empty()) text += "\n" + wired->address;
	} else if(wifi) {
		if(wifi->state != ednet::ACTIVE_ACTIVATED) {
			icon = "network-wireless-offline";
			text = subst(_("Connecting to %s..."), plain(wifi->ssid));
		} else {
			icon = wifi->strength >= 75 ? "network-wireless-signal-excellent"
			     : wifi->strength >= 50 ? "network-wireless-signal-good"
			     : wifi->strength >= 25 ? "network-wireless-signal-ok"
			                            : "network-wireless-signal-weak";
			text = subst(_("Wi-Fi: %s (%i%%)"), plain(wifi->ssid), wifi->strength);
		}
	}

	if(vpn) {
		icon = "network-vpn";
		text += "\n" + subst(_("VPN: %s"), plain(vpn->id));
	}
	if(!error.empty()) text += "\n" + plain(error);

	if(text != tip) {
		tip = text;
		tooltip(tip.c_str());
	}
	if(icon != icon_name && IconLoader::inited()) {
		icon_name = icon;
		IconLoader::set(this, icon, ICON_SIZE_SMALL);
	}
	redraw();
}

std::vector<Network::Entry> Network::entries() const {
	std::vector<Entry> list;

	if(state.has_wifi) {
		int flags = FL_MENU_TOGGLE | FL_MENU_DIVIDER;
		if(state.wifi_enabled) flags |= FL_MENU_VALUE;
		if(!state.wifi_hardware_enabled) flags |= FL_MENU_INACTIVE;
		list.push_back({What::Wifi, _("Wi-Fi"), {}, flags});

		int shown = 0;
		for(const ednet::WifiNetwork &n : state.networks) {
			if(shown++ == MENU_NETWORKS) break;
			std::string label = subst("%s  (%i%%)", plain(n.ssid), n.strength);
			/* the dots say that something is asked before connecting */
			if(n.saved.empty() && n.security != ednet::Security::Open &&
			   n.security != ednet::Security::Owe)
				label += "...";
			list.push_back({What::Network, label, n.ssid,
			                FL_MENU_TOGGLE | (n.active.empty() ? 0 : FL_MENU_VALUE)});
		}
		if(shown) list.back().flags |= FL_MENU_DIVIDER;
	}

	bool any = false;
	for(const ednet::Saved &s : state.saved) {
		if(!s.is_vpn() && !s.is_wired()) continue;
		list.push_back({What::Saved, s.is_vpn() ? subst(_("VPN: %s"), plain(s.id)) : plain(s.id),
		                s.path, FL_MENU_TOGGLE | (s.active.empty() ? 0 : FL_MENU_VALUE)});
		any = true;
	}
	if(any) list.back().flags |= FL_MENU_DIVIDER;

	list.push_back({What::Dialog, _("Network connections..."), {}, 0});
	return list;
}

void Network::open_dialog(const std::string &ssid) {
	if(ssid.empty()) ednet::spawn({CONNECTIONS_PROGRAM});
	else ednet::spawn({CONNECTIONS_PROGRAM, "--connect", ssid});
}

void Network::toggle_saved(const std::string &path) {
	const ednet::Saved *s = state.find_saved(path);
	if(!s) return;
	if(!s->active.empty()) client->deactivate(s->active, report());
	else client->activate(s->path, {}, {}, report());
}

void Network::toggle_network(const std::string &ssid) {
	const ednet::WifiNetwork *n = state.find_network(ssid);
	if(!n) return; /* out of range while the menu was open */

	if(!n->active.empty()) {
		connecting.clear();
		client->deactivate(n->active, report());
		return;
	}
	const bool passwordless = n->security == ednet::Security::Open || n->security == ednet::Security::Owe;
	if(n->saved.empty() && !passwordless) {
		open_dialog(ssid);
		return;
	}

	connecting = ssid;
	was_activating = false;
	if(!n->saved.empty()) {
		client->activate(n->saved, n->device, n->ap, report());
	} else {
		client->connect_new(ednet::wifi_settings(ssid, n->security, {}, false), n->device, n->ap,
		                    [this](const std::string &e, const std::string &, const std::string &) {
			                    error = e;
			                    schedule();
		                    });
	}
}

void Network::menu() {
	if(menu_open || !state.running) return;
	error.clear();
	if(state.wifi_enabled) client->scan(state);

	/* copies: the state can be read again while the menu is open */
	const std::vector<Entry> list = entries();
	std::vector<Fl_Menu_Item> items(list.size() + 1);
	for(size_t i = 0; i < list.size(); i++) {
		items[i].text = list[i].label.c_str();
		items[i].flags = list[i].flags;
		items[i].labelsize_ = FL_NORMAL_SIZE;
	}

	menu_open = true;
	const Fl_Menu_Item *picked = items[0].popup(x(), y());
	menu_open = false;
	color(FL_BACKGROUND_COLOR);
	redraw();
	if(!picked) return;

	const Entry &e = list[picked - items.data()];
	switch(e.what) {
		case What::Wifi:    client->set_wifi_enabled(!state.wifi_enabled, report()); break;
		case What::Network: toggle_network(e.key); break;
		case What::Saved:   toggle_saved(e.key); break;
		case What::Dialog:  open_dialog(); break;
		case What::None:    break;
	}
	loop->process();
}

int Network::handle(int e) {
	if(applet_hover_handle(this, e)) return 1;

	switch(e) {
		case FL_PUSH:
			return 1;
		case FL_RELEASE:
			if(!Fl::event_inside(this)) return 1;
			if(Fl::event_button() == FL_LEFT_MOUSE) menu();
			else open_dialog();
			return 1;
		/* reachable with Tab: Enter or Space open the menu */
		case FL_FOCUS:
		case FL_UNFOCUS:
			if(!Fl::visible_focus()) break;
			redraw();
			return 1;
		case FL_KEYBOARD:
			if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				menu();
				return 1;
			}
			break;
	}
	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Network,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Network applet",
 "0.1",
 "empty",
 "Jose Reina Leon"
)
