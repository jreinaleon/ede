// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The changes of the editor, read back with the reader of the start menu, in a temporary home.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "XdgMenuReader.h"
#include "menuedit.h"

namespace fs = std::filesystem;

#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
			std::exit(1); \
		} \
	} while (0)

static std::string slurp(const fs::path &p) {
	std::ifstream in(p);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

static const XdgMenuNode &menu(const XdgMenuNode &root, const std::string &name) {
	for (const XdgMenuNode &sub : root.submenus)
		if (sub.name == name) return sub;
	std::fprintf(stderr, "no menu %s\n", name.c_str());
	std::exit(1);
}

static const XdgMenuItem *find(const XdgMenuNode &node, const std::string &id) {
	for (const XdgMenuItem &item : node.items)
		if (item.id == id) return &item;
	return nullptr;
}

int main(int argc, char **argv) {
	CHECK(argc == 2);
	char pattern[] = "/tmp/menuedit-XXXXXX";
	const fs::path tmp = mkdtemp(pattern);
	const fs::path sys = tmp / "sys", usr = tmp / "home", cfg = tmp / "etc";
	fs::create_directories(sys / "applications/sub");
	fs::create_directories(cfg / "menus");
	fs::copy_file(argv[1], cfg / "menus/applications.menu");

	std::ofstream(sys / "applications/calc.desktop")
	    << "[Desktop Entry]\nType=Application\nName=Calc\nName[es]=Calculadora\nExec=sh -c true\n"
	       "TryExec=sh\nCategories=Utility;Science;\n\n[Desktop Action x]\nName=X\nExec=true\n";
	std::ofstream(sys / "applications/sub/tool.desktop")
	    << "[Desktop Entry]\nType=Application\nName=Tool\nExec=true\nCategories=Nothing;\nNoDisplay=true\n";

	setenv("XDG_DATA_DIRS", sys.c_str(), 1);
	setenv("XDG_DATA_HOME", usr.c_str(), 1);
	setenv("XDG_CONFIG_DIRS", cfg.c_str(), 1);
	unsetenv("XDG_MENU_PREFIX");
	setenv("LANG", "es_ES.UTF-8", 1);
	unsetenv("LC_ALL");
	unsetenv("LC_MESSAGES");

	const menuedit::Store store = menuedit::default_store();
	XdgMenuNode root;
	CHECK(xdg_menu_tree(root));
	CHECK(root.submenus.size() == 3);  // the empty one too
	CHECK(menu(root, "Games").items.empty());
	CHECK(menu(root, "Accessories").categories.front() == "Utility");
	const XdgMenuItem *calc = find(menu(root, "Accessories"), "calc.desktop");
	CHECK(calc && calc->name == "Calculadora" && !calc->hidden);
	const XdgMenuItem *tool = find(menu(root, "Other"), "sub-tool.desktop");
	CHECK(tool && tool->hidden);
	CHECK(menuedit::origin(store, calc->id, calc->path) == menuedit::Origin::SYSTEM);

	// hide: a copy of the user, the system file is not touched
	const std::string system_text = slurp(calc->path), system_path = calc->path;
	CHECK(menuedit::set_hidden(store, "calc.desktop", system_path, true));
	CHECK(slurp(system_path) == system_text);
	CHECK(xdg_menu_tree(root));
	calc = find(menu(root, "Accessories"), "calc.desktop");
	CHECK(calc && calc->hidden && calc->path == store.user + "/calc.desktop");
	CHECK(menuedit::origin(store, calc->id, calc->path) == menuedit::Origin::CHANGED);
	CHECK(slurp(calc->path).find("NoDisplay=true") != std::string::npos);
	CHECK(slurp(calc->path).find("[Desktop Action x]") != std::string::npos);
	CHECK(menuedit::set_hidden(store, calc->id, calc->path, false));

	// rename and move
	menuedit::Fields before, after;
	CHECK(menuedit::read(calc->path, before));
	after = before;
	after.name = "Cuentas";
	after.command = "true";
	const std::string moved =
	    menuedit::moved_categories(menuedit::categories_of(calc->path), {"Utility", "Core", "Game"}, "Game");
	CHECK(moved == "Game;Science;");
	CHECK(menuedit::save(store, calc->id, calc->path, before, after, &moved));
	CHECK(xdg_menu_tree(root));
	calc = find(menu(root, "Games"), "calc.desktop");
	CHECK(calc && calc->name == "Cuentas" && !calc->hidden);
	CHECK(!find(menu(root, "Accessories"), "calc.desktop"));
	CHECK(slurp(calc->path).find("TryExec=true") != std::string::npos);

	// restore
	CHECK(menuedit::remove(store, calc->id, calc->path));
	CHECK(xdg_menu_tree(root));
	calc = find(menu(root, "Accessories"), "calc.desktop");
	CHECK(calc && calc->name == "Calculadora" && calc->path == system_path);
	CHECK(!menuedit::remove(store, calc->id, calc->path));  // never a system file

	// new entries, with ids of their own
	menuedit::Fields own{"My thing!", "", "true --x", "", true};
	CHECK(menuedit::create(store, own, "Game;") == "userapp-my-thing.desktop");
	CHECK(menuedit::create(store, own, "Game;") == "userapp-my-thing-2.desktop");
	CHECK(xdg_menu_tree(root));
	const XdgMenuItem *mine = find(menu(root, "Games"), "userapp-my-thing.desktop");
	CHECK(mine && menuedit::origin(store, mine->id, mine->path) == menuedit::Origin::OWN);
	CHECK(slurp(mine->path).find("Terminal=true") != std::string::npos);

	CHECK(menuedit::command_found("sh -c x"));
	CHECK(!menuedit::command_found("no-such-program-here"));
	CHECK(!menuedit::command_found("  "));

	fs::remove_all(tmp);
	std::puts("menuedit: OK");
	return 0;
}
