// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * StatusNotifierItem support for the EDE system tray
 * Copyright (C) 2026 EDE Authors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

/*
 * Current applications put their tray icons on D-Bus (the StatusNotifierItem protocol used by
 * KDE, libappindicator/Ayatana and Qt) instead of the old XEmbed tray, which also cannot work
 * for native Wayland clients. This file implements both sides inside the tray applet:
 *
 *  - the watcher (org.kde.StatusNotifierWatcher), with which applications register their
 *    items; if another program already provides it, that one is used instead;
 *  - the host, which reads each item (icon, tooltip, menu) and shows it as a button: left
 *    click calls Activate, middle click SecondaryActivate, right click shows the item menu
 *    (com.canonical.dbusmenu) or calls ContextMenu.
 *
 * One session connection serves both sides (sdbus-c++, driven by the FLTK loop). Everything that
 * can fail on the bus is caught: without a session bus the tray simply stays empty.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "StatusNotifier.h"

#include <stdio.h>
#include <string.h>
#include <chrono>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <FL/fl_accessibility.H>
#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Shared_Image.H>

#include <sdbus-c++/sdbus-c++.h>

#include <edelib/Debug.h>
#include <edelib/IconLoader.h>
#include <edelib/SdbusFltk.h>

#include "Tray.h"

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)

#define WATCHER_NAME   "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH   "/StatusNotifierWatcher"
#define WATCHER_IFACE  "org.kde.StatusNotifierWatcher"
#define ITEM_IFACE     "org.kde.StatusNotifierItem"
#define ITEM_PATH      "/StatusNotifierItem"
#define DBUSMENU_IFACE "com.canonical.dbusmenu"
#define PROPS_IFACE    "org.freedesktop.DBus.Properties"
#define BUS_NAME       "org.freedesktop.DBus"
#define BUS_PATH       "/org/freedesktop/DBus"

#define ICON_SIZE      22
#define CALL_TIMEOUT   std::chrono::milliseconds(500)

typedef std::map<std::string, sdbus::Variant> PropMap;
/* IconPixmap: a(iiay) */
typedef sdbus::Struct<int32_t, int32_t, std::vector<uint8_t> > Pixmap;
typedef std::vector<Pixmap> PixmapList;
/* ToolTip: (sa(iiay)ss) */
typedef sdbus::Struct<std::string, PixmapList, std::string, std::string> ToolTip;
/* dbusmenu layout: (ia{sv}av) */
typedef sdbus::Struct<int32_t, PropMap, std::vector<sdbus::Variant> > MenuLayout;

/* ---------------------------------------------------------------- host: one button per item */

class SniItem;

struct SniState {
	Tray *tray;
	std::unique_ptr<sdbus::IConnection> conn;
	std::unique_ptr<sdbus::IObject>     watcher;    /* owns org.kde.StatusNotifierWatcher (when we provide it) */
	std::unique_ptr<sdbus::IProxy>      bus;        /* org.freedesktop.DBus: owner changes */
	std::unique_ptr<sdbus::IProxy>      ext_watcher;/* the watcher of another program */
	std::unique_ptr<edelib::SdbusFltk>  loop;       /* last: it is removed from FLTK first */
	bool own_watcher;
	std::list<std::string> registered; /* "busname/path" of each item, as the watcher reports them */
	std::list<SniItem*> items;
};

static std::unique_ptr<SniState> state;

static void item_menu(SniItem *item);
static void queue_refresh(const std::string &id);

class SniItem : public Fl_Button {
public:
	std::string id, bus, owner, path, menu_path, tip; /* owner: unique bus name of 'bus' */
	bool item_is_menu;
	std::unique_ptr<Fl_Image> owned_icon; /* icon built from IconPixmap */
	std::unique_ptr<sdbus::IProxy> proxy; /* the item; dropped before the connection goes away */

	SniItem(const std::string &i, const std::string &b, const std::string &p)
		: Fl_Button(0, 0, ICON_SIZE + 2, 25), id(i), bus(b), path(p), item_is_menu(false)
	{
		box(FL_FLAT_BOX);
		down_box(FL_FLAT_BOX);
	}

	~SniItem() {
		image(NULL);
	}

	void call(const char *method, bool with_coords) {
		if(!proxy) return;

		try {
			if(with_coords)
				proxy->callMethod(method).onInterface(ITEM_IFACE)
					.withArguments((int32_t)Fl::event_x_root(), (int32_t)Fl::event_y_root()).dontExpectReply();
			else
				proxy->callMethod(method).onInterface(ITEM_IFACE).dontExpectReply();
		} catch(const sdbus::Error &e) {
			E_DEBUG(E_STRLOC ": %s failed: %s\n", method, e.getMessage().c_str());
		}
	}

	int handle(int e) {
		switch(e) {
			case FL_PUSH:
				return 1;
			case FL_KEYBOARD:
				/* Enter or Space is the left click, the Menu key or Shift+F10 the right one */
				if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
					if(item_is_menu) item_menu(this);
					else call("Activate", true);
					return 1;
				}
				if(Fl::event_key() == FL_Menu || (Fl::event_key() == FL_F + 10 && Fl::event_state(FL_SHIFT))) {
					item_menu(this);
					return 1;
				}
				break;
			case FL_RELEASE:
				if(!Fl::event_inside(this)) return 1;

				if(Fl::event_button() == FL_LEFT_MOUSE && !item_is_menu)
					call("Activate", true);
				else if(Fl::event_button() == FL_MIDDLE_MOUSE)
					call("SecondaryActivate", true);
				else
					item_menu(this);
				return 1;
		}

		return Fl_Button::handle(e);
	}
};

/* pick the IconPixmap closest to the tray size and convert ARGB32 (network order) to RGBA */
static Fl_Image *image_from_pixmaps(const PixmapList &list) {
	const Pixmap *best = NULL;
	int best_diff = 1 << 30;

	for(const Pixmap &px : list) {
		int w = std::get<0>(px), h = std::get<1>(px);
		if(w <= 0 || h <= 0) continue;

		int diff = w > ICON_SIZE ? w - ICON_SIZE : ICON_SIZE - w;
		if(diff < best_diff) {
			best_diff = diff;
			best = &px;
		}
	}

	if(!best) return NULL;

	int w = std::get<0>(*best), h = std::get<1>(*best);
	const std::vector<uint8_t> &bytes = std::get<2>(*best);
	if(bytes.size() != (size_t)w * h * 4)
		return NULL;

	std::unique_ptr<uchar[]> rgba(new uchar[bytes.size()]);
	for(size_t i = 0; i < bytes.size(); i += 4) {
		rgba[i]     = bytes[i + 1];
		rgba[i + 1] = bytes[i + 2];
		rgba[i + 2] = bytes[i + 3];
		rgba[i + 3] = bytes[i];
	}

	auto img = std::make_unique<Fl_RGB_Image>(rgba.get(), w, h, 4);
	img->alloc_array = 1; /* the image frees the pixels from here on */
	rgba.release();

	if(w == ICON_SIZE && h == ICON_SIZE)
		return img.release();

	return img->copy(ICON_SIZE, ICON_SIZE);
}

/* the value of a property when it has the wanted type */
template<typename T> static bool prop_get(const PropMap &props, const char *key, T &out) {
	PropMap::const_iterator it = props.find(key);
	if(it == props.end() || !it->second.containsValueOfType<T>())
		return false;

	out = it->second.get<T>();
	return true;
}

/* read the item properties and update its button */
static void item_refresh(SniItem *item) {
	if(!item->proxy) return;

	PropMap props;
	try {
		item->proxy->callMethod("GetAll").onInterface(PROPS_IFACE).withTimeout(CALL_TIMEOUT)
			.withArguments(std::string(ITEM_IFACE)).storeResultsTo(props);
	} catch(const sdbus::Error &) {
		return;
	}

	std::string icon_name, theme_path, title, status;
	PixmapList pixmaps;
	sdbus::ObjectPath menu;
	ToolTip tt;
	bool b;

	prop_get(props, "IconName", icon_name);
	prop_get(props, "IconThemePath", theme_path);
	prop_get(props, "IconPixmap", pixmaps);
	prop_get(props, "Title", title);
	prop_get(props, "Status", status);

	if(prop_get(props, "ItemIsMenu", b))
		item->item_is_menu = b;
	if(prop_get(props, "Menu", menu))
		item->menu_path = menu;
	if(prop_get(props, "ToolTip", tt) && !std::get<2>(tt).empty())
		item->tip = std::get<2>(tt);

	if(item->tip.empty())
		item->tip = title;
	item->tooltip(item->tip.empty() ? NULL : item->tip.c_str());
	/* an icon alone says nothing to a screen reader */
	fl_accessible_name(item, item->tip.empty() ? item->id.c_str() : item->tip.c_str());

	/* an item that does not want attention right now */
	if(status == "Passive") {
		item->hide();
		return;
	}
	item->show();

	Fl_Image *img = NULL;
	item->owned_icon.reset();

	if(!icon_name.empty()) {
		/* an absolute path, a file in the item's own theme path, or a name from the icon theme */
		if(icon_name[0] == '/')
			img = Fl_Shared_Image::get(icon_name.c_str(), ICON_SIZE, ICON_SIZE);
		if(!img && !theme_path.empty()) {
			std::string p = theme_path + "/" + icon_name + ".png";
			img = Fl_Shared_Image::get(p.c_str(), ICON_SIZE, ICON_SIZE);
		}
		if(!img && IconLoader::inited())
			img = IconLoader::get(icon_name.c_str(), ICON_SIZE_SMALL);
	}

	if(!img && !pixmaps.empty()) {
		item->owned_icon.reset(image_from_pixmaps(pixmaps));
		img = item->owned_icon.get();
	}

	item->image(img);
	item->label(img ? NULL : "?");
	item->redraw();
}

/* "busname/path", ":1.5", "org.kde.StatusNotifierItem-123-1" or a path plus the sender */
static void split_service(const char *service, const char *sender, std::string &bus, std::string &path) {
	if(service[0] == '/') {
		bus = sender ? sender : "";
		path = service;
		return;
	}

	const char *slash = strchr(service, '/');
	if(slash) {
		bus.assign(service, slash - service);
		path = slash;
	} else {
		bus = service;
		path = ITEM_PATH;
	}
}

static SniItem *find_item_by_bus(const char *bus) {
	for(std::list<SniItem*>::iterator it = state->items.begin(); it != state->items.end(); ++it)
		if((*it)->bus == bus || (*it)->owner == bus) return *it;
	return NULL;
}

static void host_add_item(const std::string &id) {
	for(std::list<SniItem*>::iterator it = state->items.begin(); it != state->items.end(); ++it)
		if((*it)->id == id) return;

	std::string bus, path;
	split_service(id.c_str(), NULL, bus, path);
	if(bus.empty()) return;

	auto owned = std::make_unique<SniItem>(id, bus, path); /* until the tray takes it */
	SniItem *item = owned.get();
	state->items.push_back(item);
	item->owner = bus;

	try {
		/* items often register a well-known name, but the bus reports departures by unique name */
		if(bus[0] != ':') {
			std::string owner;
			state->bus->callMethod("GetNameOwner").onInterface(BUS_NAME).withTimeout(CALL_TIMEOUT)
				.withArguments(bus).storeResultsTo(owner);
			item->owner = owner;
		}

		item->proxy = sdbus::createProxy(*state->conn, sdbus::ServiceName{bus}, sdbus::ObjectPath{path});

		/* the item tells us when its icon, tooltip or status change */
		const char *sigs[] = { "NewIcon", "NewToolTip", "NewStatus", "NewTitle", 0 };
		for(int i = 0; sigs[i]; i++)
			item->proxy->uponSignal(sigs[i]).onInterface(ITEM_IFACE).call([id]() { queue_refresh(id); });
	} catch(const sdbus::Error &e) {
		/* the application is gone or never existed: no button for it */
		E_DEBUG(E_STRLOC ": item %s not usable: %s\n", id.c_str(), e.getMessage().c_str());
		state->items.remove(item);
		return;
	}

	item_refresh(item);
	state->tray->add_to_tray(owned.release());
}

static void host_remove_item(const std::string &id) {
	for(std::list<SniItem*>::iterator it = state->items.begin(); it != state->items.end(); ++it) {
		if((*it)->id == id) {
			SniItem *item = *it;
			state->items.erase(it);
			item->proxy.reset();
			/* remove_from_tray() deletes the widget */
			state->tray->remove_from_tray(item);
			return;
		}
	}
}

/* ---------------------------------------------------------------- item menus (com.canonical.dbusmenu) */

struct MenuEntry {
	int id;
	std::string label;
	bool enabled, separator, submenu_start, toggle, checked;
};

/* flatten the layout (ia{sv}av) into FLTK menu order, opening and closing submenus */
static void collect_menu(const MenuLayout &node, std::vector<MenuEntry> &out, bool is_root) {
	const PropMap &props = std::get<1>(node);

	MenuEntry e = { std::get<0>(node), "", true, false, false, false, false };
	bool visible = true, has_children = false;
	std::string str;
	bool b;
	int32_t n;

	if(prop_get(props, "label", str)) {
		/* dbusmenu marks mnemonics with '_', FLTK with '&' */
		for(const char *p = str.c_str(); *p; p++) {
			if(*p == '_' && p[1] == '_') { e.label += '_'; p++; }
			else if(*p == '_') e.label += '&';
			else if(*p == '&') e.label += "&&";
			else if(*p == '/') e.label += "\\/";
			else e.label += *p;
		}
	}
	if(prop_get(props, "enabled", b)) e.enabled = b;
	if(prop_get(props, "visible", b)) visible = b;
	if(prop_get(props, "type", str)) e.separator = (str == "separator");
	if(prop_get(props, "toggle-type", str)) e.toggle = !str.empty();
	if(prop_get(props, "toggle-state", n)) e.checked = (n == 1);
	if(prop_get(props, "children-display", str)) has_children = (str == "submenu");

	if(!visible) return;

	const std::vector<sdbus::Variant> &children = std::get<2>(node);
	has_children = has_children || !children.empty();

	if(!is_root) {
		e.submenu_start = has_children;
		out.push_back(e);
	}

	if(has_children || is_root) {
		for(const sdbus::Variant &child : children) {
			if(child.containsValueOfType<MenuLayout>())
				collect_menu(child.get<MenuLayout>(), out, false);
		}

		if(!is_root) {
			MenuEntry end = { -1, "", true, false, false, false, false };
			out.push_back(end);
		}
	}
}

static void menu_event(SniItem *item, int id) {
	try {
		auto menu = sdbus::createProxy(*state->conn, sdbus::ServiceName{item->bus}, sdbus::ObjectPath{item->menu_path});
		menu->callMethod("Event").onInterface(DBUSMENU_IFACE)
			.withArguments((int32_t)id, std::string("clicked"), sdbus::Variant((int32_t)0), (uint32_t)0)
			.dontExpectReply();
	} catch(const sdbus::Error &e) {
		E_DEBUG(E_STRLOC ": menu event failed: %s\n", e.getMessage().c_str());
	}
}

static bool show_dbusmenu(SniItem *item) {
	if(item->menu_path.empty() || item->menu_path == "/") return false;

	std::vector<MenuEntry> entries;

	try {
		auto menu = sdbus::createProxy(*state->conn, sdbus::ServiceName{item->bus}, sdbus::ObjectPath{item->menu_path});

		/* let the application update the menu before it is shown */
		try {
			bool ignored;
			menu->callMethod("AboutToShow").onInterface(DBUSMENU_IFACE).withTimeout(CALL_TIMEOUT)
				.withArguments((int32_t)0).storeResultsTo(ignored);
		} catch(const sdbus::Error &) { }

		/* only the properties used here */
		std::vector<std::string> wanted = { "type", "label", "enabled", "visible", "toggle-type", "toggle-state", "children-display" };

		uint32_t revision;
		MenuLayout layout;
		menu->callMethod("GetLayout").onInterface(DBUSMENU_IFACE).withTimeout(CALL_TIMEOUT)
			.withArguments((int32_t)0, (int32_t)-1, wanted).storeResultsTo(revision, layout);

		collect_menu(layout, entries, true);
	} catch(const sdbus::Error &) {
		return false;
	}

	if(entries.empty()) return false;

	/* FLTK menu: one item per entry, a NULL text item closes a submenu or the whole menu */
	std::vector<Fl_Menu_Item> menu(entries.size() + 1);
	memset(menu.data(), 0, sizeof(Fl_Menu_Item) * menu.size());

	size_t n = 0;
	for(size_t i = 0; i < entries.size(); i++) {
		MenuEntry &e = entries[i];

		if(e.id == -1) {
			n++; /* zeroed item ends the submenu */
			continue;
		}

		if(e.separator) {
			/* FLTK draws a separator under the previous item */
			if(n > 0) menu[n - 1].flags |= FL_MENU_DIVIDER;
			continue;
		}

		Fl_Menu_Item &m = menu[n++];
		m.text = entries[i].label.c_str();
		m.argument((long)e.id);
		if(!e.enabled) m.flags |= FL_MENU_INACTIVE;
		if(e.submenu_start) m.flags |= FL_SUBMENU;
		if(e.toggle) m.flags |= FL_MENU_TOGGLE | (e.checked ? FL_MENU_VALUE : 0);
	}

	if(n == 0) return false;

	const Fl_Menu_Item *picked = menu[0].popup(Fl::event_x(), Fl::event_y());
	if(picked && !(picked->flags & FL_SUBMENU))
		menu_event(item, (int)picked->argument());

	return true;
}

static void item_menu(SniItem *item) {
	if(!show_dbusmenu(item))
		item->call("ContextMenu", true);
}

/* ---------------------------------------------------------------- watcher */

static void watcher_signal(const char *member, const std::string *arg) {
	try {
		auto s = state->watcher->createSignal(sdbus::InterfaceName{WATCHER_IFACE}, sdbus::SignalName{member});
		if(arg) s << *arg;
		state->watcher->emitSignal(s);
	} catch(const sdbus::Error &e) {
		E_DEBUG(E_STRLOC ": signal %s failed: %s\n", member, e.getMessage().c_str());
	}
}

/*
 * Items are added from the event loop, not from inside the D-Bus callback: the host asks the
 * item for its properties with a blocking call, and the item is itself still waiting for the
 * reply to RegisterStatusNotifierItem, which leaves only when the callback returns.
 */
static std::list<std::string> pending_items;

static void add_pending_items(void *) {
	while(state && !pending_items.empty()) {
		std::string id = pending_items.front();
		pending_items.pop_front();
		host_add_item(id);
	}
}

static void queue_item(const std::string &id) {
	pending_items.push_back(id);
	Fl::add_timeout(0.0, add_pending_items);
}

/* the same for refreshing an item after it signalled a change */
static std::list<std::string> pending_refresh;

static void refresh_pending_items(void *) {
	while(state && !pending_refresh.empty()) {
		std::string id = pending_refresh.front();
		pending_refresh.pop_front();

		for(std::list<SniItem*>::iterator it = state->items.begin(); it != state->items.end(); ++it) {
			if((*it)->id == id) {
				item_refresh(*it);
				state->tray->redraw();
				break;
			}
		}
	}
}

static void queue_refresh(const std::string &id) {
	pending_refresh.push_back(id);
	Fl::add_timeout(0.0, refresh_pending_items);
}

static void watcher_register(const std::string &id) {
	for(std::list<std::string>::iterator it = state->registered.begin(); it != state->registered.end(); ++it)
		if(*it == id) return;

	state->registered.push_back(id);
	watcher_signal("StatusNotifierItemRegistered", &id);
	queue_item(id);
}

static void watcher_unregister_bus(const char *bus) {
	for(std::list<std::string>::iterator it = state->registered.begin(); it != state->registered.end(); ) {
		std::string b, p;
		split_service(it->c_str(), NULL, b, p);

		SniItem *item = find_item_by_bus(bus);
		if(b == bus || (item && item->id == *it)) {
			std::string id = *it;
			it = state->registered.erase(it);
			watcher_signal("StatusNotifierItemUnregistered", &id);
			host_remove_item(id);
		} else {
			++it;
		}
	}
}

/* RegisterStatusNotifierItem (STRING service): a bus name, a path or "busname/path" */
static void watcher_register_item(const std::string &service) {
	/* a bare path needs the sender of the call */
	std::string sender = state->watcher->getCurrentlyProcessedMessage().getSender();

	std::string bus, path;
	split_service(service.c_str(), sender.c_str(), bus, path);
	watcher_register(bus + path);
}

static void create_watcher(void) {
	using sdbus::registerMethod;
	using sdbus::registerProperty;
	using sdbus::registerSignal;

	state->watcher = sdbus::createObject(*state->conn, sdbus::ObjectPath{WATCHER_PATH});

	/* the standard Properties and Introspectable interfaces come with the object */
	state->watcher->addVTable(
		registerMethod("RegisterStatusNotifierItem").implementedAs(watcher_register_item),
		/* we are the host, there is nothing else to remember */
		registerMethod("RegisterStatusNotifierHost").implementedAs([](const std::string &) { }),
		registerProperty("RegisteredStatusNotifierItems").withGetter([]() {
			return std::vector<std::string>(state->registered.begin(), state->registered.end());
		}),
		registerProperty("IsStatusNotifierHostRegistered").withGetter([]() { return true; }),
		registerProperty("ProtocolVersion").withGetter([]() { return (int32_t)0; }),
		registerSignal("StatusNotifierItemRegistered").withParameters<std::string>(),
		registerSignal("StatusNotifierItemUnregistered").withParameters<std::string>(),
		registerSignal("StatusNotifierHostRegistered")
	).forInterface(WATCHER_IFACE);
}

/* ---------------------------------------------------------------- host signals */

/* a program left the bus: drop its items */
static void name_owner_changed(const std::string &name, const std::string &, const std::string &new_owner) {
	if(!state || !new_owner.empty()) return;

	if(state->own_watcher)
		watcher_unregister_bus(name.c_str());
	else {
		SniItem *item;
		while((item = find_item_by_bus(name.c_str())) != NULL)
			host_remove_item(item->id);
	}
}

/* another program is the watcher: register as host and load the items it already has */
static void use_external_watcher(void) {
	state->ext_watcher = sdbus::createProxy(*state->conn, sdbus::ServiceName{WATCHER_NAME}, sdbus::ObjectPath{WATCHER_PATH});

	/* items from an external watcher */
	state->ext_watcher->uponSignal("StatusNotifierItemRegistered").onInterface(WATCHER_IFACE)
		.call([](const std::string &id) { queue_item(id); });
	state->ext_watcher->uponSignal("StatusNotifierItemUnregistered").onInterface(WATCHER_IFACE)
		.call([](const std::string &id) { host_remove_item(id); });

	try {
		state->ext_watcher->callMethod("RegisterStatusNotifierHost").onInterface(WATCHER_IFACE).withTimeout(CALL_TIMEOUT)
			.withArguments(std::string(state->conn->getUniqueName()));

		sdbus::Variant v = state->ext_watcher->getProperty("RegisteredStatusNotifierItems").onInterface(WATCHER_IFACE);
		if(v.containsValueOfType<std::vector<std::string> >()) {
			for(const std::string &id : v.get<std::vector<std::string> >())
				host_add_item(id);
		}
	} catch(const sdbus::Error &e) {
		E_DEBUG(E_STRLOC ": external watcher: %s\n", e.getMessage().c_str());
	}
}

bool status_notifier_start(Tray *tray) {
	if(state) return true;

	state = std::make_unique<SniState>();
	state->tray = tray;
	state->own_watcher = false;

	try {
		state->conn = sdbus::createSessionBusConnection();
		state->bus = sdbus::createProxy(*state->conn, sdbus::ServiceName{BUS_NAME}, sdbus::ObjectPath{BUS_PATH});
		state->bus->uponSignal("NameOwnerChanged").onInterface(BUS_NAME).call(name_owner_changed);
	} catch(const sdbus::Error &) {
		state.reset();
		return false;
	}

	state->loop.reset(new edelib::SdbusFltk(*state->conn));

	try {
		state->conn->requestName(sdbus::ServiceName{WATCHER_NAME});
		state->own_watcher = true;
		create_watcher();
		watcher_signal("StatusNotifierHostRegistered", NULL);
	} catch(const sdbus::Error &) {
		E_DEBUG(E_STRLOC ": another StatusNotifierWatcher is running, using it\n");
		state->own_watcher = false;
		state->watcher.reset();
		use_external_watcher();
	}

	return true;
}

void status_notifier_stop(void) {
	if(!state) return;

	/* the tray deletes its children (the item buttons) itself, but their proxies must go first */
	Fl::remove_timeout(add_pending_items);
	Fl::remove_timeout(refresh_pending_items);
	pending_items.clear();
	pending_refresh.clear();
	for(std::list<SniItem*>::iterator it = state->items.begin(); it != state->items.end(); ++it)
		(*it)->proxy.reset();
	state->items.clear();

	/* 'state' is already empty while the old one is torn down */
	std::unique_ptr<SniState> last = std::move(state);
}
