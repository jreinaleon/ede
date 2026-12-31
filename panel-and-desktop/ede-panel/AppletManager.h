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

#ifndef __APPLETMANAGER_H__
#define __APPLETMANAGER_H__

#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <memory>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <vector>
#include "Applet.h"

class  Panel;
class  Fl_Widget;
struct AppletData;

typedef std::list<std::unique_ptr<AppletData>> AList;
typedef AList::iterator AListIter;

class AppletManager {
private:
	AList applet_list;
	bool load(const std::string &dir, const std::string &name);
public:
	AppletManager();
	~AppletManager();

	/*
	 * Makes the panel hold exactly these applets, in this order: loads and creates the new
	 * ones, destroys the ones left out and moves the rest without creating them again.
	 */
	void set(Panel *p, const std::string &dir, const std::vector<std::string> &names);
	void clear(Panel *p);
	/* appends the applet widgets, in the configured order */
	void widgets(std::vector<Fl_Widget*> &out) const;
	/* the names of the applets that have nothing to show now (no hardware, an empty tray) */
	std::vector<std::string> hidden() const;

	bool get_applet_options(Fl_Widget *o, unsigned long &opts);
	unsigned int napplets(void) const { return applet_list.size(); }
};

#endif
