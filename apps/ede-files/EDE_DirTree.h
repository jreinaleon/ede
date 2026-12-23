/*
 *
 * EDE Directory tree class
 * Part of edelib.
 * Copyright (c) 2005-2007 EDE Authors.
 *
 * This program is licenced under terms of the 
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */



#include <deque>
#include <string>
#include "Fl_Icon_Browser.h"
#include <stdlib.h>
#include <string.h>



class DirTree : public Fl_Icon_Browser
{
	bool show_hidden_;
	bool ignore_case_;
	bool subdir_scan(int line);
	int find_best_match(const char* path, int parent=0);

	// Fl_Browser copies the text of a line but not its data: the paths live here
	std::deque<std::string> paths_;
	void* keep_path(const std::string& path) { return paths_.emplace_back(path).data(); }

public:

	DirTree(int X, int Y, int W, int H, const char *l = 0) : Fl_Icon_Browser(X, Y, W, H, l), show_hidden_(false), ignore_case_(false) {
		type(FL_HOLD_BROWSER);
	}

	// Load top-level directories into widget
	void init();

	// Set given directory as current. Returns false if directory doesn't exist
	// (the closest parent directory will be selected)
	bool set_current(const char* path);

  // Return full system path to given item
	const char* system_path(int i) const { return (const char*)data(i); }

	// Shortcut function to redraw directory tree
	void reload() {
		const char* focused = system_path(get_focus());
		const std::string path = focused ? focused : "";
		clear();
		init();
		set_current(path.c_str());
		redraw();
	}

	// setter/getter methods for flags
	void show_hidden(bool show) { show_hidden_= show; }
	bool show_hidden() const {return show_hidden_;}
	void ignore_case(bool i) { ignore_case_= i; }
	bool ignore_case() const {return ignore_case_;}
};

//}


//
//
