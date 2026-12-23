// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Bluetooth applet for ede-panel (BlueZ).
 *
 * The icon says whether the radio is on. A click opens a menu with the Bluetooth switch, the
 * paired devices (connect and disconnect) and the devices dialog (ede-bluetooth-conf), which
 * also pairs new ones. Without BlueZ or without an adapter the applet takes no room.
 */

#include "Applet.h"
#include "AppletHover.h"
#include "BluetoothClient.h"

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

#define DEVICES_PROGRAM "ede-bluetooth-conf"
#define MENU_DEVICES 12    /* more do not fit a menu; the dialog lists them all */
#define SETTLE_TIME  0.4   /* BlueZ announces one change with many signals */

/* text for a menu or a tooltip: FLTK reads '&' and a leading '@' as markup */
static std::string plain(const std::string &text) {
	std::string out;
	for(char c : text) {
		out += c;
		if(c == '&' || c == '@') out += c;
	}
	return out;
}

static std::string subst(const char *fmt, const std::string &a, int b = 0) {
	char buf[512];
	snprintf(buf, sizeof(buf), fmt, a.c_str(), b);
	return buf;
}

static std::string device_label(const edblue::Device &d) {
	if(d.battery < 0) return plain(d.name);
	return subst("%s  (%i%%)", plain(d.name), d.battery);
}

class Bluetooth : public Fl_Box {
private:
	enum class What { Power, Device, Dialog };
	struct Entry {
		What what;
		std::string label, key; /* key: device path */
		int flags;
	};

	std::unique_ptr<sdbus::IConnection>  bus;
	std::unique_ptr<edelib::SdbusFltk>   loop;
	std::unique_ptr<edblue::Client>      client;
	edblue::Snapshot state;
	std::string tip;
	const char *icon_name = nullptr;
	std::string error; /* last refusal of BlueZ, shown in the tooltip */
	bool menu_open = false;

	static void refresh_cb(void *o) { static_cast<Bluetooth *>(o)->refresh(); }

	void schedule() {
		if(!Fl::has_timeout(refresh_cb, this)) Fl::add_timeout(SETTLE_TIME, refresh_cb, this);
	}

	edblue::Client::Done report() {
		return [this](const std::string &e) {
			error = e;
			schedule();
		};
	}

	void refresh();
	void update_view();
	std::vector<Entry> entries() const;
	void menu();

public:
	Bluetooth();
	~Bluetooth() override { Fl::remove_timeout(refresh_cb, this); }
	int handle(int e) override;
	void draw() override {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

Bluetooth::Bluetooth() : Fl_Box(0, 0, 30, 25) {
	box(FL_FLAT_BOX);
	hide();

	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<edblue::Client>(*bus);
	} catch(const sdbus::Error &) {
		return; /* no system bus: nothing to show, ever */
	}

	client->on_changed([this]() { schedule(); });
	loop = std::make_unique<edelib::SdbusFltk>(*bus);
	refresh();
}

void Bluetooth::refresh() {
	if(!client) return;
	state = client->read();
	/* the blocking call of read() may have queued signals */
	loop->process();

	/* hidden while there is no adapter, and back when one appears */
	if(state.has_adapter != (visible() != 0)) {
		if(state.has_adapter) show();
		else hide();
		EDE_PANEL_APPLET_RELAYOUT(this);
		if(parent()) parent()->redraw();
	}
	if(state.has_adapter) update_view();
}

void Bluetooth::update_view() {
	const char *icon = "bluetooth-disabled";
	std::string text = _("Bluetooth is off");

	if(state.adapter.powered) {
		icon = "bluetooth-active";
		text = _("Bluetooth is on");
		for(const edblue::Device &d : state.devices)
			if(d.connected) text += "\n" + device_label(d);
	}
	if(!error.empty()) text += "\n" + plain(edblue::printable(error));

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

std::vector<Bluetooth::Entry> Bluetooth::entries() const {
	std::vector<Entry> list;

	int flags = FL_MENU_TOGGLE | FL_MENU_DIVIDER;
	if(state.adapter.powered) flags |= FL_MENU_VALUE;
	list.push_back({What::Power, _("Bluetooth"), {}, flags});

	int shown = 0;
	for(const edblue::Device &d : state.devices) {
		if(!state.adapter.powered || !d.paired || shown == MENU_DEVICES) continue;
		list.push_back({What::Device, device_label(d), d.path,
		                FL_MENU_TOGGLE | (d.connected ? FL_MENU_VALUE : 0)});
		shown++;
	}
	if(shown) list.back().flags |= FL_MENU_DIVIDER;

	list.push_back({What::Dialog, _("Bluetooth devices..."), {}, 0});
	return list;
}

void Bluetooth::menu() {
	if(menu_open || !state.has_adapter) return;
	error.clear();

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
		case What::Power:
			client->set_powered(state.adapter.path, !state.adapter.powered, report());
			break;
		case What::Device: {
			const edblue::Device *d = state.find(e.key);
			if(!d) break; /* removed while the menu was open */
			if(d->connected) client->disconnect(e.key, report());
			else client->connect(e.key, report());
			break;
		}
		case What::Dialog:
			edblue::spawn({DEVICES_PROGRAM});
			break;
	}
	loop->process();
}

int Bluetooth::handle(int e) {
	if(applet_hover_handle(this, e)) return 1;

	switch(e) {
		case FL_PUSH:
			return 1;
		case FL_RELEASE:
			if(!Fl::event_inside(this)) return 1;
			if(Fl::event_button() == FL_LEFT_MOUSE) menu();
			else edblue::spawn({DEVICES_PROGRAM});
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
 Bluetooth,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Bluetooth applet",
 "0.1",
 "empty",
 "Jose Reina Leon"
)
