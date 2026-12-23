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

#ifndef __XDGMENUREADER_H__
#define __XDGMENUREADER_H__

#include <FL/Fl_Menu_Item.H>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <memory>
#include <vector>

using std::string;
using std::list;

typedef std::list<std::string> StrList;
typedef std::list<std::string>::iterator StrListIt;

void xdg_menu_dump_for_test_suite(void);
/* all locations where menu files are stored */
void xdg_menu_applications_location(StrList &lst);

/* the menu as data, for ede-menu-edit */
struct XdgMenuItem {
	std::string id, path, name, icon, comment;
	bool hidden = false;  /* NoDisplay or Hidden: not in the menu */
};

struct XdgMenuNode {
	std::string name, icon;
	std::vector<std::string> categories;  /* the ones that put an entry here */
	bool only_unallocated = false;        /* takes what no other menu took */
	std::vector<XdgMenuItem> items;
	std::vector<XdgMenuNode> submenus;
};

/*
 * Every menu (empty ones too) with every entry, also the hidden ones. False if there is no
 * menu file.
 */
bool xdg_menu_tree(XdgMenuNode &root);

struct XdgMenuContent;

XdgMenuContent *xdg_menu_load(void);
void            xdg_menu_delete(XdgMenuContent *c);
Fl_Menu_Item   *xdg_menu_to_fltk_menu(XdgMenuContent *c);

#endif
