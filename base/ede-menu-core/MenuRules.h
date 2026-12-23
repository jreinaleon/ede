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

#ifndef __MENURULES_H__
#define __MENURULES_H__

#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <memory>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>

using std::list;
using std::string;

struct MenuRules;
class DesktopEntry;

typedef std::list<std::unique_ptr<MenuRules>> MenuRulesList;
typedef MenuRulesList::iterator MenuRulesListIt;

enum {
	MENU_RULES_OPERATOR_NONE,
	MENU_RULES_OPERATOR_FILENAME,
	MENU_RULES_OPERATOR_CATEGORY,
	MENU_RULES_OPERATOR_AND,
	MENU_RULES_OPERATOR_OR,
	MENU_RULES_OPERATOR_NOT,
	MENU_RULES_OPERATOR_ALL
};

struct MenuRules {
	short  rule_operator;
	std::string data;

	MenuRulesList subrules;
};

/* the new rule is owned by 'rules' */
MenuRules *menu_rules_append_rule(MenuRulesList &rules, short rule, const char *data);

bool       menu_rules_eval(MenuRules *m, DesktopEntry *en);

#endif
