// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * The panel.applets value as the window shows it: the left and the right side of the panel,
 * each from left to right. In the value the left side is written from the left and the right
 * side from the right edge, which is how the panel places them.
 */

#ifndef __PANELAPPLETS_H__
#define __PANELAPPLETS_H__

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

struct Applet {
	std::string name;   /* file name without ".so" */
	bool        right;  /* side of the panel */
	bool        shown;
};

struct PanelApplets {
	std::vector<Applet>      left, right; /* from left to right */
	std::vector<std::string> missing;     /* configured but not installed: kept as they are */
};

/* comma separated names, blanks around them left out, each once */
inline std::vector<std::string> split_applets(std::string_view value) {
	std::vector<std::string> names;
	while(!value.empty()) {
		std::size_t comma = value.find(',');
		std::string_view tok = value.substr(0, comma);
		value.remove_prefix(comma == std::string_view::npos ? value.size() : comma + 1);

		std::size_t first = tok.find_first_not_of(" \t\r\n");
		if(first == std::string_view::npos)
			continue;
		std::string name(tok.substr(first, tok.find_last_not_of(" \t\r\n") - first + 1));
		if(std::find(names.begin(), names.end(), name) == names.end())
			names.push_back(name);
	}
	return names;
}

/* 'installed' says which applets there are and on which side each one goes */
inline PanelApplets arrange_applets(std::string_view value, const std::vector<Applet> &installed) {
	PanelApplets out;
	std::vector<std::string> names = split_applets(value);

	for(const std::string &name : names) {
		auto it = std::find_if(installed.begin(), installed.end(),
		                       [&name](const Applet &a) { return a.name == name; });
		if(it == installed.end())
			out.missing.push_back(name);
		else
			(it->right ? out.right : out.left).push_back({name, it->right, true});
	}
	std::reverse(out.right.begin(), out.right.end());

	/* the ones switched off: after the left side and before the right one, towards the middle */
	std::vector<Applet> off_right;
	for(const Applet &a : installed) {
		if(std::find(names.begin(), names.end(), a.name) != names.end())
			continue;
		if(a.right)
			off_right.push_back({a.name, true, false});
		else
			out.left.push_back({a.name, false, false});
	}
	out.right.insert(out.right.begin(), off_right.begin(), off_right.end());
	return out;
}

/* the value to save */
inline std::string join_applets(const PanelApplets &p) {
	std::string value;
	auto add = [&value](const std::string &name) {
		if(!value.empty()) value += ',';
		value += name;
	};
	for(const Applet &a : p.left)
		if(a.shown) add(a.name);
	for(auto it = p.right.rbegin(); it != p.right.rend(); ++it)
		if(it->shown) add(it->name);
	for(const std::string &name : p.missing)
		add(name);
	return value;
}

#endif
