// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdio.h>
#include "PanelApplets.h"

static int failures = 0;

#define CHECK(cond) \
	do { if(!(cond)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

int main() {
	const std::vector<Applet> installed = {
		{"clock", true, false}, {"menu", false, false}, {"pager", false, false},
		{"tray", true, false}, {"volume", true, false}
	};

	CHECK(split_applets(" a, b ,,a,c\n") == (std::vector<std::string>{"a", "b", "c"}));
	CHECK(split_applets("").empty());

	PanelApplets p = arrange_applets("menu,clock,gone,tray", installed);
	CHECK(p.left.size() == 2 && p.left[0].name == "menu" && p.left[0].shown);
	CHECK(p.left[1].name == "pager" && !p.left[1].shown);
	/* right side from left to right: the switched off one, then tray, then the clock at the edge */
	CHECK(p.right.size() == 3 && p.right[0].name == "volume" && !p.right[0].shown);
	CHECK(p.right[1].name == "tray" && p.right[2].name == "clock");
	CHECK(p.missing == std::vector<std::string>{"gone"});
	CHECK(join_applets(p) == "menu,clock,tray,gone");

	p.right[0].shown = true;
	CHECK(join_applets(p) == "menu,clock,tray,volume,gone");

	/* what is saved reads back as the same value */
	CHECK(join_applets(arrange_applets(join_applets(p), installed)) == join_applets(p));

	/* a switched off one stays left of the window list, also once ticked and saved */
	const std::vector<Applet> with_list = {
		{"menu", false, false}, {"quick_launch", false, false}, {"taskbar", false, false, true}
	};
	PanelApplets q = arrange_applets("menu,taskbar", with_list);
	CHECK(q.left.size() == 3 && q.left[1].name == "quick_launch" && !q.left[1].shown);
	q.left[1].shown = true;
	CHECK(join_applets(q) == "menu,quick_launch,taskbar");

	/* and the quick launch goes beside the menu button */
	const std::vector<Applet> with_pager = {
		{"pager", false, false}, {"quick_launch", false, false},
		{"start_menu", false, false}, {"taskbar", false, false, true}
	};
	PanelApplets r = arrange_applets("start_menu,pager,taskbar", with_pager);
	CHECK(r.left.size() == 4 && r.left[1].name == "quick_launch");
	r.left[1].shown = true;
	CHECK(join_applets(r) == "start_menu,quick_launch,pager,taskbar");

	/* "Move up" goes past what the panel does not show: switched off, or hidden by itself */
	std::vector<Applet> s = {{"tray", true, true}, {"network", true, true},
	                         {"brightness", true, true}, {"cpu", true, false}, {"volume", true, true}};
	const std::vector<std::string> hidden = {"brightness"};
	CHECK(move_target(s, 4, -1, hidden) == 1);
	CHECK(move_target(s, 1, 1, hidden) == 4);
	CHECK(move_target(s, 2, -1, hidden) == 1); /* a hidden one moves one place */
	CHECK(move_target(s, 0, -1, hidden) == 0);
	move_applet(s, 4, 1);
	CHECK(s[1].name == "volume" && s[2].name == "network" && s[4].name == "cpu");
	move_applet(s, 1, 4);
	CHECK(s[1].name == "network" && s[4].name == "volume");

	return failures ? 1 : 0;
}
