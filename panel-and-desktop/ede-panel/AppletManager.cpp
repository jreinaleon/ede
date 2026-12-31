// SPDX-FileCopyrightText: 2012 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012 Sanel Zukan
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
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include <dlfcn.h>
#include <string.h>
#include <edelib/Debug.h>
#include <edelib/Nls.h>
#include <algorithm>
#include <FL/Fl_Group.H>

#include <FL/Fl_Widget.H>
#include "AppletManager.h"
#include "Panel.h"

using std::string;
using std::list;

struct AppletData {
	std::string            name;
	void                  *dl;
	Fl_Widget             *awidget; /* widget from the applet */
	AppletInfo            *ainfo;   /* applet informations */

	applet_create_t       create_func;
	applet_destroy_t      destroy_func;

	applet_destroy_info_t destroy_info_func;
};

/*
 * The widget goes, the library stays loaded until the panel quits: unloading one while
 * something it started (a library thread, a registered type) is still alive would crash,
 * and the applet may be switched on again.
 */
static void destroy_widget(Panel *p, AppletData *a) {
	if(!a->awidget)
		return;
	p->remove(a->awidget);
	(a->destroy_func)(a->awidget);
	a->awidget = NULL;
}

static void clear_applet(AppletData *a) {
	E_RETURN_IF_FAIL(a != NULL);

	/* clear applet information first */
	if(a->ainfo) {
		E_DEBUG(E_STRLOC ": Cleaning class %s\n", a->ainfo->klass_name);
		(a->destroy_info_func)(a->ainfo);
	}

	dlclose(a->dl);
}

struct DlCloser {
	void operator()(void *h) const { dlclose(h); }
};

AppletManager::AppletManager() = default;
AppletManager::~AppletManager() = default;

/*
 * Each applet has a gettext domain of its own ("/x/start_menu.so" -> "ede-applet-start-menu"),
 * installed where the panel's translations are.
 */
static void bind_applet_domain(const char *path) {
	const char *slash = strrchr(path, '/');
	string name = slash ? slash + 1 : path;
	name.erase(std::min(name.find('.'), name.size()));
	std::replace(name.begin(), name.end(), '_', '-');
	name.insert(0, "ede-applet-");

	bindtextdomain(name.c_str(), bindtextdomain("ede-panel", NULL));
	bind_textdomain_codeset(name.c_str(), "UTF-8");
}

bool AppletManager::load(const std::string &dir, const std::string &name) {
	const std::string file = dir + "/" + name + ".so";
	const char *path = file.c_str();
	dlerror();
	const char *dl_err = NULL;

	bind_applet_domain(path);
	/* closed again when the plugin turns out to be unusable */
	std::unique_ptr<void, DlCloser> handle(dlopen(path, RTLD_LAZY));
	void *a = handle.get();
	if(!a) {
		dl_err = dlerror();
		E_WARNING(_("%s: Unable to load '%s': '%s'\n"), E_STRLOC, path, dl_err);
		return false;
	}

	/* first check if we have valid plugin by requesting version function */
	void *av = (applet_version_t*)dlsym(a, "ede_panel_applet_get_iface_version");
	if(!av) {
		dl_err = dlerror();
		E_WARNING(_("%s: Invalid ede-panel plugin. The plugin will not be loaded\n"), E_STRLOC);
		return false;
	}

	applet_version_t avf = (applet_version_t)av;
	if((avf)() > EDE_PANEL_APPLET_INTERFACE_VERSION) {
		E_WARNING(_("%s: This plugin requries newer ede-panel version\n"), E_STRLOC);
		return false;
	}

	void *ac = (applet_create_t*)dlsym(a, "ede_panel_applet_create");
	if(!ac) {
		dl_err = dlerror();
		E_WARNING(_("%s: Unable to find 'create' function in ede-panel plugin: '%s'\n"), E_STRLOC, dl_err);
		return false;
	}

	void *ad = (applet_destroy_t*)dlsym(a, "ede_panel_applet_destroy");
	if(!ad) {
		dl_err = dlerror();
		E_WARNING(_("%s: Unable to find 'destroy' function in ede-plugin plugin: '%s'\n"), E_STRLOC, dl_err);
		return false;
	}

	void *agi = (applet_get_info_t*)dlsym(a, "ede_panel_applet_get_info");
	if(!agi) {
		dl_err = dlerror();
		E_WARNING(_("%s: Don't know how to fetch applet information: '%s'\n"), E_STRLOC, dl_err);
		return false;
	}

	void *adi = (applet_destroy_info_t*)dlsym(a, "ede_panel_applet_destroy_info");
	if(!adi) {
		dl_err = dlerror();
		E_WARNING(_("%s: Don't know how to clean applet information: '%s'\n"), E_STRLOC, dl_err);
		return false;
	}

	auto data = std::make_unique<AppletData>();
	data->name = name;
	data->dl = handle.release();
	data->awidget = NULL;

	data->create_func       = (applet_create_t)ac;
	data->destroy_func      = (applet_destroy_t)ad;
	data->destroy_info_func = (applet_destroy_info_t)adi;

	applet_get_info_t get_info_func = (applet_get_info_t)agi;

	/* load applet info first, so we can even use it when widget wasn't created yet */
	data->ainfo = (get_info_func)();
	E_DEBUG(E_STRLOC ": Loading class %s\n", data->ainfo->klass_name);

	applet_list.push_back(std::move(data));
	return true;
}

void AppletManager::set(Panel *p, const std::string &dir, const std::vector<std::string> &names) {
	/* the wanted ones move to the front, in order; what is left behind them is switched off */
	AListIter next = applet_list.begin();
	for(const std::string &name : names) {
		auto named = [&name](const std::unique_ptr<AppletData> &a) { return a->name == name; };
		if(std::any_of(applet_list.begin(), next, named))
			continue; /* listed twice */

		AListIter it = std::find_if(next, applet_list.end(), named);
		if(it == applet_list.end()) {
			if(!load(dir, name))
				continue;
			it = std::prev(applet_list.end());
		}

		if(it == next)
			++next;
		else
			applet_list.splice(next, applet_list, it);
	}

	for(AListIter it = next; it != applet_list.end(); ++it)
		destroy_widget(p, it->get());

	for(AListIter it = applet_list.begin(); it != next; ++it) {
		AppletData *a = it->get();
		if(!a->awidget) {
			/* applets count on having their parent while they are created (the window list) */
			Fl_Group::current(p);
			a->awidget = a->create_func();
			Fl_Group::current(NULL);
		}
		p->add(a->awidget);
	}
}

void AppletManager::clear(Panel *p) {
	for(const auto &a : applet_list) {
		destroy_widget(p, a.get());
		clear_applet(a.get());
	}
	applet_list.clear();
}

std::vector<std::string> AppletManager::hidden() const {
	std::vector<std::string> names;
	for(const auto &a : applet_list)
		/* an empty tray is 1 wide */
		if(a->awidget && (!a->awidget->visible() || a->awidget->w() <= 1))
			names.push_back(a->name);
	return names;
}

void AppletManager::widgets(std::vector<Fl_Widget*> &out) const {
	for(const auto &a : applet_list)
		if(a->awidget)
			out.push_back(a->awidget);
}

bool AppletManager::get_applet_options(Fl_Widget *o, unsigned long &opts) {
	AListIter it = applet_list.begin(), ite = applet_list.end();

	for(; it != ite; ++it) {
		if(o == (*it)->awidget) {
			opts = (*it)->ainfo->options;
			return true;
		}
	}

	return false;
}
