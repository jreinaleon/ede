/*
 *
 * ede-files - EDE File Manager
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2007 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */


#include <filesystem>
#include <unistd.h>
#include <ctype.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h> // timer in cb_open
#include <sys/resource.h> // for core dumps
#include <unistd.h> // for getuid & getgid

#include <FL/Fl.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/filename.H>
#include <FL/Fl_File_Input.H> // location bar

#include <edelib/Ede.h>
#include <edelib/Util.h>
#include <edelib/DirWatch.h>
#include <edelib/IconTheme.h> // for setting the icon theme
#include <edelib/MessageBox.h>
#include <edelib/MimeType.h>
#include <edelib/Nls.h>
#include <edelib/Db.h>
#include <edelib/Run.h>
#include <string>
#include <edelib/StrUtil.h>
#include <edelib/ToolBar.h>
#include <edelib/Window.h>

#include "EDE_FileView.h" // our file view widget
#include "EDE_DirTree.h" // directory tree
#include "Util.h" // ex-edelib
#include "OpenWith.h"  // Open with... window
#include "Properties.h"  // File properties window

#include <memory>
#include <string_view>
#include <vector>
#include "ScanDir.h"
#include "fileops.h" // file operations
#include "filesystem.h" // filesystem support
#include "ede_strverscmp.h" // local copy of strverscmp
#include "mailcap.h" // handling mailcap file
#include <edelib/MimeApps.h>




edelib::Window* win;
FileView* view;
Fl_Menu_Bar* main_menu;
Fl_Box* statusbar;
DirTree* dirtree;
Fl_Tile* tile;
Fl_Group* location_bar;
Fl_File_Input* location_input;
Fl_Menu_Button* context_menu;
OpenWith *ow;

edelib::MimeType mime_resolver;

struct stat64 stat_buffer;

// global values

std::string current_dir;
bool showhidden;
bool semaphore;
bool dirsfirst;
bool ignorecase;
bool showtree;
bool showlocation;
int tree_width;
bool notify_available;


// constants

const int default_window_width = 600;
const int default_window_height = 400;
const int menubar_height = 30;
const int bars_height = menubar_height + edelib::ToolBar::HEIGHT; // menu and toolbar
const int location_bar_height = 40;
const int statusbar_height = 24;
const int statusbar_width = 400;
const bool dumpcore_on_exec = true; // if external handler crashes

int default_tree_width=150;



/*-----------------------------------------------------------------
	Subclassed Window for handling F8 key to switch between
	icon view and list view
-------------------------------------------------------------------*/

void iconsview_cb(Fl_Widget*, void*);
void listview_cb(Fl_Widget*, void*); 

class FilesWindow : public edelib::Window {
public:
	FilesWindow (int W, int H, const char* title=0) : edelib::Window(W,H,title) {}
	FilesWindow (int X, int Y, int W, int H, const char* title=0) : 
		edelib::Window(X,Y,W,H,title) {}

	int handle(int e) {
		// Have F8 function as switch between active views
		if (e == FL_KEYBOARD && Fl::event_key()==FL_F+8) {
			void* p = nullptr;
			if (view->type() == FILE_DETAILS_VIEW) {
				iconsview_cb(main_menu,p);
			} else {
				listview_cb(main_menu,p);
			}
			return 1;
		}
		return edelib::Window::handle(e);
	}
};



/*-----------------------------------------------------------------
	Some improvements to Fl_File_Input, that should be added 
	upstream:
	* enable to set shortcut in label (STR 1770 for Fl_Input_)
	* navigate using Ctrl+arrow (jump to dir separator)
-------------------------------------------------------------------*/

class My_File_Input : public Fl_File_Input {
	int shortcut_;
public:
	My_File_Input(int X,int Y,int W,int H,const char *label=0) : Fl_File_Input(X,Y,W,H,label) {
		set_flag(SHORTCUT_LABEL);
		shortcut_ = 0;
	}

	int shortcut() const {return shortcut_;}
	void shortcut(int s) {shortcut_ = s;}

	int handle(int e) {
		if (e==FL_SHORTCUT) {
			if (!(shortcut() ? Fl::test_shortcut(shortcut()) : test_shortcut())) return 0;
			if (Fl::visible_focus() && handle(FL_FOCUS)) Fl::focus(this);
			return 1;
		}
		if (e==FL_KEYDOWN) {
			if (Fl::event_state(FL_CTRL)) {
				const char* v = value();
				if (Fl::event_key()==FL_Left) {
					for (int i=static_cast<int>(insert_position())-2; i>=0; i--)
						if (v[i]=='/') {
							if (Fl::event_state(FL_SHIFT))
								insert_position(i+1,mark()); 
							else
								insert_position(i+1,i+1); 
							break; 
						}
					return 1; // don't go out
				}
				if (Fl::event_key()==FL_Right) {
					for (int i=static_cast<int>(insert_position())+1; i<static_cast<int>(strlen(v)); i++)
						if (v[i]=='/') { 
							if (Fl::event_state(FL_SHIFT))
								insert_position(i+1,mark()); 
							else
								insert_position(i+1,i+1); 
							break; 
						}
					return 1; // don't go out
				}
			}
		}
		return Fl_File_Input::handle(e);
	}
};



/*-----------------------------------------------------------------
	loaddir() and friends
-------------------------------------------------------------------*/


// Use local copy of strverscmp
static int ede_versionsort(const struct dirent** a, const struct dirent** b) {
	return ede_strverscmp((*a)->d_name,(*b)->d_name);
}

// Modification of versionsort which ignores case
static int ede_versioncasesort(const struct dirent** a, const struct dirent** b) {
	std::string ma = (*a)->d_name, mb = (*b)->d_name;
	for(char& c : ma)
		c = (char)tolower((unsigned char)c);
	for(char& c : mb)
		c = (char)tolower((unsigned char)c);
	return ede_strverscmp(ma.c_str(),mb.c_str());
}


// Return a string describing permissions relative to the current user
const char* permission_text(mode_t mode, uid_t uid, gid_t gid) {
	static uid_t uuid = getuid();
	static gid_t ugid = getgid();
	// use geteuid() and getegid()? what's the difference?
	if (S_ISDIR(mode)) {
		// Directory
		if (uid == uuid) { 
			if (!(mode&S_IXUSR))
				return _("Can't enter directory");
			if (!(mode&S_IRUSR))
				return _("Can't list directory");
			if (!(mode&S_IWUSR))
				return _("Can't add, delete, rename files"); // shorter description?
			return _("Full permissions");
		} else if (gid == ugid) {
			if (!(mode&S_IXGRP))
				return _("Can't enter directory");
			if (!(mode&S_IRGRP))
				return _("Can't list directory");
			if (!(mode&S_IWGRP))
				return _("Can't add, delete, rename files");
			return _("Full permissions");
		} else {
			if (!(mode&S_IXOTH))
				return _("Can't enter directory");
			if (!(mode&S_IROTH))
				return _("Can't list directory");
			if (!(mode&S_IWOTH))
				return _("Can't add, delete, rename files");
			return _("Full permissions");
		}
	} else {
		// Regular file (anything else should have similar permissions)
		if (uid == uuid) {
			if ((mode&S_IXUSR) && (mode&S_IRUSR) && (mode&S_IWUSR))
				return _("Read, write, execute");
			if ((mode&S_IRUSR) && (mode&S_IWUSR))
				return _("Read, write");
			if ((mode&S_IXUSR) && (mode&S_IRUSR))
				return _("Read only, execute");
			if ((mode&S_IRUSR))
				return _("Read only");
			// ignore weird permissions such as "write only"
			return _("Not readable");
		} else if (gid == ugid) {
			if ((mode&S_IXGRP) && (mode&S_IRGRP) && (mode&S_IWGRP))
				return _("Read, write, execute");
			if ((mode&S_IRGRP) && (mode&S_IWGRP))
				return _("Read, write");
			if ((mode&S_IXGRP) && (mode&S_IRGRP))
				return _("Read only, execute");
			if ((mode&S_IRGRP))
				return _("Read only");
			return _("Not readable");
		} else {
			if ((mode&S_IXOTH) && (mode&S_IROTH) && (mode&S_IWOTH))
				return _("Read, write, execute");
			if ((mode&S_IROTH) && (mode&S_IWOTH))
				return _("Read, write");
			if ((mode&S_IXOTH) && (mode&S_IROTH))
				return _("Read only, execute");
			if ((mode&S_IROTH))
				return _("Read only");
			return _("Not readable");
		}
	}
}

// This function loads list of files in path into main view
void loaddir(const char *path) {
	if (semaphore) return; // Prevent loaddir to interrupt previous loaddir - that can result in crash
	semaphore=true;


	std::error_code ec;
	const std::string old_dir = current_dir; // Restore olddir in case of error

	// Sometimes path points into current_dir
	const std::string requested = path;

	// Set current_dir  ( fl_filename_isdir() thinks that / isn't a dir :(
	if (requested=="/" || fl_filename_isdir(requested.c_str())) {
		if (requested.starts_with("~/")) // Expand tilde
			current_dir = edelib::dir_home() + requested.substr(1);
		else if (!requested.starts_with('/')) { // Relative path
			std::string_view rest = requested;
			if (rest.starts_with("./")) rest.remove_prefix(2); // remove '.'
			else if (rest.starts_with('.') && !rest.starts_with("..")) rest.remove_prefix(1);
			current_dir = std::filesystem::current_path(ec).string() + "/";
			current_dir += rest;
		} else
			current_dir = requested;
	} else {
		edelib::alert(_("Directory not found: %s"),requested.c_str());
		semaphore=false;
		return;
	}

	// Trailing slash should always be there
	if (!current_dir.ends_with('/')) current_dir += '/';

	// Compact dotdot (..)
	for (auto dots = current_dir.find("/../"); dots != std::string::npos; dots = current_dir.find("/../")) {
		const auto parent = dots==0 ? std::string::npos : current_dir.rfind('/', dots-1);
		const auto start = parent==std::string::npos ? 0 : parent;
		current_dir.erase(start, dots+3-start);
	}

	// List all files in directory
	const std::vector<std::string> names = scan_names(current_dir.c_str(), ignorecase ? ede_versioncasesort : ede_versionsort);

	if (names.empty()) { // there should always be at least '.' and '..'
		edelib::alert(_("Permission denied!"));
		current_dir = old_dir;
		semaphore=false;
		return;
	}

	// Ok, now we know everything is fine...

	// Remove old watch and add new one
	edelib::DirWatch::remove(old_dir.c_str());
	edelib::DirWatch::add(current_dir.c_str(), edelib::DW_CREATE | edelib::DW_DELETE | edelib::DW_ATTRIB | edelib::DW_RENAME | edelib::DW_MODIFY);

	// Update directory tree
	if (showtree) dirtree->set_current(current_dir.c_str());
	location_input->value(current_dir.c_str());

	// set window label
	// copy_label() is a method that calls strdup() and later free()
	win->copy_label(tsprintf(_("%s - File manager"), my_filename_name(current_dir.c_str()).c_str()).c_str());
	statusbar->copy_label(tsprintf(_("Scanning directory %s..."), current_dir.c_str()).c_str());

	view->clear();

	std::vector<std::unique_ptr<FileItem>> item_list;

	for (const std::string& n : names) {
		// don't show . (current directory)
		if (n==".") continue;

		// hide files with dot except .. (up directory)
		if (!showhidden && n.starts_with('.') && n!="..") continue;

		// hide files ending with tilde (backup)
		if (!showhidden && n.ends_with('~')) continue;

		const std::string full = current_dir + n;
		if (full.size() >= FL_PATH_MAX) continue; // path too long
		const char* fullpath = full.c_str();

		if (stat64(fullpath,&stat_buffer)) continue; // happens when user has traverse but not read privilege

		auto item = std::make_unique<FileItem>();
		item->name = n;
		item->realpath = fullpath;
		item->date = nice_time(stat_buffer.st_mtime);
		item->permissions = permission_text(stat_buffer.st_mode,stat_buffer.st_uid,stat_buffer.st_gid);
		if (n=="..") {
			// item->icon = "go-up"; // undo is prettier?!
			// in edeneu theme, I prefer go-jump rotated 180 degrees... in crystalsvg, undo is best
			item->icon = "edit-undo";
			item->description = _("Go up");
			item->size = "";
		} else if (S_ISDIR(stat_buffer.st_mode)) { // directory
			item->icon = "folder";
			item->description = _("Directory");
			// item->name += "/";
			item->size = "";
			item->realpath += "/";
		} else {
			item->icon = "empty"; //in crystalsvg "misc" is better...
			// NOTE: "empty" is *not* listed in icon-naming-spec [1], but is present in 
			// both KDE and GNOME themes.
			// [1] http://standards.freedesktop.org/icon-naming-spec/icon-naming-spec-0.8.html
			item->description = _("Unknown");
			item->size = nice_size(stat_buffer.st_size);
		}

		item_list.push_back(std::move(item));
	}


	// Populate view
	for (const auto& item : item_list)
		if (item->description == _("Go up"))
			view->add(item.get());
	if (dirsfirst) {
		for (const auto& item : item_list)
			if (item->description == _("Directory"))
				view->add(item.get());
		for (const auto& item : item_list)
			if (item->description != _("Directory") && item->description != _("Go up"))
				view->add(item.get());
	} else {
		for (const auto& item : item_list)
			if (item->description != _("Go up"))
				view->add(item.get());
	}
	view->redraw();
	Fl::check();

	// Update mime types - can be slow...
	for (const auto& item : item_list) {
		if (item->description != _("Directory") && item->description != _("Go up")) {
			mime_resolver.set(item->realpath.c_str());
			std::string desc = mime_resolver.comment();
			// First letter of desc should be upper case:
			if (desc.length()>0 && desc[0]>='a' && desc[0]<='z') desc[0] = desc[0]-'a'+'A';
			const std::string icon = mime_resolver.icon_name();
			if (desc!="" || icon!="") {
				if (desc != "") item->description = desc;
				if (icon != "") item->icon = icon;
				view->update(item.get());
			}
			Fl::check(); // keep interface responsive while updating mimetypes
		}
	}

	semaphore=false;

	// Get partition size and free space
	double totalsize, freesize;
	if (fs_usage(current_dir.c_str(),totalsize,freesize)) {
		double percent = (totalsize-freesize)/totalsize*100;
		const char* mount = find_fs_for(current_dir.c_str());
		statusbar->copy_label(tsprintf(_("Filesystem %s, Size %s, Free %s (%4.1f%% used)"), mount ? mount : "", nice_size(totalsize).c_str(), nice_size(freesize).c_str(), percent).c_str());
	} else
		statusbar->label(_("Error reading filesystem information!"));
}


// true if a program is the default for the type of the file (ede-mimeapps.list, mimeapps.list).
// The file must be the one mime_resolver was set to.
static bool has_default_app(const char *path) {
	std::vector<std::string> types = {mime_resolver.type()};
	if (mime_resolver.subclass_of("text/plain"))
		types.push_back("text/plain");
	return !edelib::mimeapps::find(types, path).argv.empty();
}

/*-----------------------------------------------------------------
	file_open()
-------------------------------------------------------------------*/

// This function will open a file using a handler according to its MIME type
// and the action parameter
void file_open(const char* path, MailcapAction action) {

	if (!path) return; // nothing focused
	if (stat64(path,&stat_buffer)) return; // stat error
	if (S_ISDIR(stat_buffer.st_mode)) {  // directories are handled internally
		loaddir(path);
		return;
	}

	// Find opener
	mime_resolver.set(path);
//	char* opener = simpleopener(mime_resolver.type().c_str());
	const char* opener = mailcap_opener(mime_resolver.type().c_str(), action);

	struct rlimit rlim; rlim_t old_rlimit = 0;
	if (dumpcore_on_exec) {
		getrlimit (RLIMIT_CORE, &rlim);
		old_rlimit = rlim.rlim_cur; // keep previous rlimit
		rlim.rlim_cur = RLIM_INFINITY;
		setrlimit (RLIMIT_CORE, &rlim);
	}

	// opener should contain %s; it comes from a file, so it is not used as a printf format
	const std::string command = opener ? mailcap_command(opener, path) : "";

	if (action == MAILCAP_EXEC) {
		// File is an executable - run it
		edelib::run_async("%s", edelib::shell_quote(path).c_str());
	} else if (mime_resolver.type() == "application/x-executable") {
		edelib::MessageBox mb;
		mb.label(_("Warning"));
		mb.set_text(tsprintf(_("The file \"%s\" is an executable program. Do you want to run it? It might be a virus!"), fl_filename_name(path)).c_str());
		mb.set_theme_icon(MSGBOX_ICON_WARNING);
		mb.add_button(_("&No"), edelib::MSGBOX_BUTTON_RETURN);
		mb.add_button(_("&Yes"));
		int k=mb.run();
		if (k==1) k=edelib::run_async("%s", edelib::shell_quote(path).c_str());
	} else if (opener) {
		edelib::run_async("%s", command.c_str());
	} else if (action == MAILCAP_VIEW && has_default_app(path)) {
		edelib::run_async("ede-launch %s", edelib::shell_quote(path).c_str());
	} else {
		// Show "Open with..." dialog
		ow->show(path, mime_resolver.type().c_str(), mime_resolver.type().c_str());
	}

	if (dumpcore_on_exec) {
		rlim.rlim_cur = old_rlimit;
		setrlimit (RLIMIT_CORE, &rlim);
	}
}



/*-----------------------------------------------------------------
	Main menu and other callbacks
-------------------------------------------------------------------*/


// ------------ Main menu callbacks


// File menu

// File > Open
// This callback is also called by doubleclicking on file list and from context menu
void open_cb(Fl_Widget*w, void*data) {
	// Ignore any other caller / event
	if (Fl::event_clicks() || Fl::event_key() == FL_Enter || w==main_menu || w==context_menu) {
		// Prevent calling two times rapidly
		// (e.g. sloppy double/triple/quadruple click)
		const int min_secs = 1; // min. number of secs between two calls
		static timeval tm = {0,0};
		timeval newtm;
		gettimeofday(&newtm,0);
		if (newtm.tv_sec - tm.tv_sec < min_secs || (newtm.tv_sec-tm.tv_sec==min_secs && newtm.tv_usec<tm.tv_usec)) return; 
		tm=newtm;

		// Nothing is selected!?
		// This can happen while ede-files is loading
		if (view->get_focus()==0) return; 

		file_open(view->path(view->get_focus()), MAILCAP_VIEW);
	}
}

// File > Open with...
// TODO: make a list of openers etc.
void openwith_cb(Fl_Widget*, void*) {

	const char* file;
	if((file = view->path(view->get_focus()))){
		mime_resolver.set(file);
		ow->show(file, mime_resolver.type().c_str(), mime_resolver.comment().c_str());
	}
	// else show a dialog that nothing has been selected (or ignore)
} 

// File > New (another ede-files window)
void new_cb(Fl_Widget*, void*) {
	// FIXME: use program path, in case it's not in PATH
	// quoted: a folder name with spaces was split into two arguments
	edelib::run_async("ede-files %s", edelib::shell_quote(current_dir.c_str()).c_str());
}

// File > Quit
void quit_cb(Fl_Widget*, void*) { win->hide(); }

// Options in Edit menu
void cut_cb(Fl_Widget*, void*) { do_cut_copy(false); }
void copy_cb(Fl_Widget*, void*) { do_cut_copy(true); }
void paste_cb(Fl_Widget*, void*) { Fl::paste(*view,1); } // view->handle() will call do_paste()
void delete_cb(Fl_Widget*, void*) { do_delete(); }
void viewrename_cb(Fl_Widget*, void*) { view->start_rename(); } // Just call view's rename functionality

// Options in View menu

// View > Directory tree
void showtree_cb(Fl_Widget*, void*) {
	showtree = !showtree;
	if (!showtree) {
		tree_width = dirtree->w();
		tile->move_intersection(default_tree_width, 1, 1, 1); // NOTE this doesn't always work!
	} else {
		int currentw = dirtree->w();
		tile->move_intersection(currentw, 1, tree_width, 1);
		dirtree->set_current(current_dir.c_str());
	}
}

// View > Refresh (and also F5 key)
void refresh_cb(Fl_Widget*, void*) { 
	loaddir(current_dir.c_str()); 
}

// View > Location bar
void locationbar_cb(Fl_Widget*, void*) {
	showlocation = !showlocation;
	if (showlocation) {
		location_bar->show();
		location_bar->resize(0, bars_height, win->w(), location_bar_height);
		tile->resize(0, bars_height+location_bar_height, win->w(), win->h()-bars_height-location_bar_height-statusbar_height);
		win->init_sizes();
		win->redraw();
	} else {
		location_bar->resize(0, bars_height, win->w(), 0);
		tile->resize(0, bars_height, win->w(), win->h()-bars_height-statusbar_height);
		location_bar->hide();
		win->init_sizes();
		win->redraw();
	}
}

// View > Hidden files
void showhidden_cb(Fl_Widget*, void*) { 
	showhidden=!showhidden; 
	dirtree->show_hidden(showhidden);
	dirtree->reload(); 
	loaddir(current_dir.c_str()); 
}

// View > Sort > Ignore case
void case_cb(Fl_Widget*, void*) { 
	ignorecase=!ignorecase;
	dirtree->ignore_case(ignorecase);
	dirtree->reload(); 
	loaddir(current_dir.c_str()); 
}

// View > Sort > Directories first
void dirsfirst_cb(Fl_Widget*, void*) { 
	dirsfirst=!dirsfirst; 
	loaddir(current_dir.c_str()); 
}


// This fn changes menu and so must be implemented after menu definition
void update_menu_item(const char* label, bool value);

// View > Icons
void iconsview_cb(Fl_Widget*, void*) {
	if (view->type() != FILE_ICON_VIEW) {  
		view->type(FILE_ICON_VIEW);
		loaddir(current_dir.c_str());
		update_menu_item(_("&Icons"),true);
		update_menu_item(_("&Detailed list"),false);
	}
}

// View > Detailed list
void listview_cb(Fl_Widget*, void*) { 
	if (view->type() != FILE_DETAILS_VIEW) {
		view->type(FILE_DETAILS_VIEW); 
		loaddir(current_dir.c_str());
		update_menu_item(_("&Icons"),false);
		update_menu_item(_("&Detailed list"),true);
	}
}

// Help > About ede-files
void about_cb(Fl_Widget*, void*) { fprintf(stderr, "callback\n"); }

// Help > About EDE
void aboutede_cb(Fl_Widget*, void*) { 
	// Sanel created an external app for About EDE called eabout
	edelib::run_sync("ede-about", false);
}




// ------------ Other callbacks


// Context menu callbacks (items are displayed depending on type)
void fileedit_cb(Fl_Widget*w, void*) {
	file_open(view->path(view->get_focus()), MAILCAP_EDIT);
}
void fileprint_cb(Fl_Widget*w, void*) {
	file_open(view->path(view->get_focus()), MAILCAP_PRINT);
}
void fileexec_cb(Fl_Widget*w, void*) {
	file_open(view->path(view->get_focus()), MAILCAP_EXEC);
}
void props_cb(Fl_Widget*, void*) { 
	const char* path = view->path(view->get_focus());
	if (!path) return; // nothing focused (chosen from the menu bar)
	Properties p(path);
	p.show();
	Fl::run();
}
// Other options use callbacks from Edit menu


// Directory tree callback
void tree_cb(Fl_Widget*, void*) {
	if (Fl::event_clicks() || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
		int selected = dirtree->get_focus();
		loaddir((char*)dirtree->data(selected));
	}
}


// This callback handles location input: changing the directory, autocomplete 
// and callbacks for shortcut buttons
// location_input is set to FL_WHEN_CHANGED
void location_input_cb(Fl_Widget*, void*) {
	if (Fl::event_key() == FL_Enter || Fl::event()==FL_RELEASE)
		// second event is click on button
		loaddir(location_input->value()); 

	if (Fl::event()==FL_KEYDOWN && Fl::event_key()!=FL_BackSpace && Fl::event_key()!=FL_Delete) {
		// Pressing a key in Fl_Input will automatically replace selection with that char
		// So there are really two possibilities:
		//   1. Cursor is at the end, we add autocomplete stuff at cursor pos
		//   2. Cursor is in the middle, we do nothing

		const char* loc = location_input->value(); // shortcut
		if (strlen(loc)<1 || loc[strlen(loc)-1]=='/') return;
		uint pos = location_input->insert_position();
		if (pos!=strlen(loc)) return; // cursor in the middle
		int mark = location_input->mark();

		// To avoid scandir, we will use view contents
		if ((strlen(loc)>current_dir.size()) && (!strchr(loc+current_dir.size(),'/'))) {
			int i;
			for (i=1; i<=view->size(); i++) {
				const char* p = view->path(i);
				if ((p[strlen(p)-1] == '/') && (strncmp(loc, p, strlen(loc))==0))
					break;
			}

			if (i<=view->size()) {
				location_input->replace(pos, mark, view->path(i)+pos);
				location_input->insert_position(pos, pos);
				location_input->mark(strlen(view->path(i)));
			}
			// else beep();  ??

		} else {
			// sigh, we need to scandir....
			const char* k;
			if (!(k=strrchr(loc,'/'))) return;
			const std::string updir(loc, k-loc+1);

			std::string p;
			bool found = false;
			for (const std::string& name : scan_names(updir.c_str(), versionsort)) {
				p = updir + name;

				struct stat buf;
				if (stat(p.c_str(),&buf)) continue; // happens when user has traverse but not read privilege
				if (S_ISDIR(buf.st_mode)) {
					p += '/';
					if (p.starts_with(loc)) {
						found = true;
						break;
					}
				}
			}
			if (found && pos <= p.size()) {
				location_input->replace(pos, mark, p.c_str()+pos);
				location_input->insert_position(pos, pos);
				location_input->mark(p.size());
			}
			// else beep();  ??
		}
	}
}


// Callback called by edelib::DirWatch
void directory_change_cb(const char* dir, const char* what_changed, int flags, void* d) {
	if (!what_changed || flags==edelib::DW_REPORT_NONE) return; // edelib whas unable to figure out what exactly changed
	if (current_dir!=dir) return; // for some reason we're being notified about non-current dir

	// Find item in view
	int found=-1;
	for (int i=1; i<=view->size(); i++) {
		std::string_view item = view->path(i);
		if (!item.starts_with(dir)) continue;
		item.remove_prefix(strlen(dir));
		if (item.ends_with('/')) item.remove_suffix(1); // folders
		if (item == what_changed) { found=i; break; }
	}

	// If item was changed, it's simplest to remove it from the list then add it again
	if (found>-1) view->remove(found);
	if (flags==edelib::DW_REPORT_DELETE) return; // delete ends here

	// Adding new item - code mostly copied from loaddir()
	// TODO: create a separate function for this
	const std::string full = std::string(dir) + what_changed;
	const char* fullpath = full.c_str();

	if (stat64(fullpath,&stat_buffer)) return; // happens when user has traverse but not read privilege

	const auto item = std::make_unique<FileItem>();
	item->name = what_changed;
	item->realpath = fullpath;
	item->date = nice_time(stat_buffer.st_mtime);
	item->permissions = permission_text(stat_buffer.st_mode,stat_buffer.st_uid,stat_buffer.st_gid);
	if (strcmp(what_changed,"..")==0) {
		item->icon = "edit_undo";
		item->description = _("Go up");
		item->size = "";
	} else if (S_ISDIR(stat_buffer.st_mode)) { // directory
		item->icon = "folder";
		item->description = _("Directory");
		// item->name += "/";
		item->size = "";
		item->realpath += "/";
	} else {
		item->icon = "empty";
		item->description = _("Unknown");
		item->size = nice_size(stat_buffer.st_size);
	}

	view->add(item.get());
	view->redraw();

	mime_resolver.set(fullpath);
	std::string desc,icon;
	desc = mime_resolver.comment();
	// First letter of desc should be upper case:
	if (desc.length()>0 && desc[0]>='a' && desc[0]<='z') desc[0] = desc[0]-'a'+'A';
	icon = mime_resolver.icon_name();
	if (desc!="" || icon!="") {
		if (desc != "") item->description = desc;
		if (icon != "") item->icon = icon;
		view->update(item.get());
	}
	view->redraw();
}

/*-----------------------------------------------------------------
	Load / store user preferences
-------------------------------------------------------------------*/

void load_preferences() {
	bool icons_view=false;
	int winw, winh;

	edelib::Db db;
	db.open_default();
	auto flag = [&](const char *key, bool dflt) { return db.get_long(key, dflt) != 0; };

	showhidden = flag("files.show_hidden", false); // Show hidden files
	dirsfirst = flag("files.dirs_first", true); // Directories before ordinary files
	ignorecase = flag("files.ignore_case", true); // Ignore case when sorting
	showlocation = flag("files.show_location", true); // Show location bar
	showtree = flag("files.show_tree", false); // Show directory tree
	icons_view = flag("files.icons_view", false); // Show icons (if false, show details)

	winw = (int)db.get_long("files.window_width", 600); // Window dimensions
	winh = (int)db.get_long("files.window_height", 400);

	// Apply settings
	if (winw!=default_window_width || winh!=default_window_height)
		win->resize(win->x(),win->y(),winw,winh);

	// Location and tree are currently shown - we just need to hide them if neccessary

	if (!showlocation) {
		showlocation = !showlocation; //locationbar_cb will revert
		locationbar_cb(win,0); 
		update_menu_item(_("&Location bar"),showlocation);
	}
	if (!showtree) {
		showtree = !showtree; // showtree_cb will revert
		showtree_cb(win,0);
		update_menu_item(_("Directory &tree"),showtree);
	}
	if (icons_view) iconsview_cb(win,0); else listview_cb(win,0);
	update_menu_item(_("&Hidden files"),showhidden);
	update_menu_item(_("D&irectories first"),dirsfirst);
}


void save_preferences() {
	edelib::Db db;
	if (!db.open_default(true)) {
		fprintf(stderr, "ede-files: %s\n", db.error().c_str());
		return;
	}
	auto put = [&](const char *key, int value) { db.set(key, std::to_string(value)); };

	put("files.show_hidden", showhidden ? 1 : 0); // Show hidden files
	put("files.dirs_first", dirsfirst ? 1 : 0); // Directories before ordinary files
	put("files.ignore_case", ignorecase ? 1 : 0); // Ignore case when sorting
	put("files.show_location", showlocation ? 1 : 0); // Show location bar
	put("files.show_tree", showtree ? 1 : 0); // Show directory tree
	put("files.icons_view", view->type() == FILE_ICON_VIEW ? 1 : 0); // Show icons (if false, show details)

	put("files.window_width", win->w()); // Window dimensions
	put("files.window_height", win->h());
}



/*-----------------------------------------------------------------
	Menu definitions
-------------------------------------------------------------------*/


// Main menu
Fl_Menu_Item main_menu_definition[] = {
	{N_("&File"),	0, 0, 0, FL_SUBMENU},
		{N_("&Open"),		FL_CTRL+'o',	open_cb},
		{N_("Open &with..."),	0,		openwith_cb,	0,FL_MENU_DIVIDER},
//		{N_("Open &location"),	0,		location_cb,	0,FL_MENU_DIVIDER},
		{N_("&New window"),	FL_CTRL+'n',	new_cb,		0,FL_MENU_DIVIDER},
		{N_("&Quit"),		FL_CTRL+'q',	quit_cb},
		{0},

	{N_("&Edit"),	0, 0, 0, FL_SUBMENU},
		{N_("&Cut"),		FL_CTRL+'x',	cut_cb},
		{N_("C&opy"),		FL_CTRL+'c',	copy_cb},
		{N_("&Paste"),		FL_CTRL+'v',	paste_cb},
		{N_("&Rename"),		FL_F+2,		viewrename_cb},
		{N_("&Delete"),		FL_Delete,	delete_cb,	0,	FL_MENU_DIVIDER},
		{N_("Prop&erties"),	FL_CTRL+'p',	props_cb},
		{0},

	{N_("&View"),	0, 0, 0, FL_SUBMENU},
		{N_("&Icons"),		0,		iconsview_cb,	0,	FL_MENU_TOGGLE},
		{N_("&Detailed list"),	0,		listview_cb,	0,	FL_MENU_TOGGLE|FL_MENU_VALUE|FL_MENU_DIVIDER}, 
		{N_("Directory &tree"),	FL_F+9,		showtree_cb,	0,	FL_MENU_TOGGLE|FL_MENU_VALUE},
		{N_("&Location bar"),	FL_F+10,	locationbar_cb,	0,	FL_MENU_TOGGLE|FL_MENU_VALUE},
		{N_("&Hidden files"),	0,		showhidden_cb,	0,	FL_MENU_TOGGLE|FL_MENU_DIVIDER},
		{N_("&Refresh"),		FL_F+5,		refresh_cb},
		{N_("&Sort"),	0, 0, 0, FL_SUBMENU},
			{N_("&Case sensitive"),	0,	case_cb,	0,	FL_MENU_TOGGLE},
			{N_("D&irectories first"), 0,	dirsfirst_cb,	0,	FL_MENU_TOGGLE|FL_MENU_VALUE},
			{0},
		{0},

	{N_("&Help"),	0, 0, 0, FL_SUBMENU},
		{N_("&About File Manager"), 0,		about_cb}, // coming soon
		{N_("&About EDE"), 	0,		aboutede_cb}, // coming soon
		{0},
	{0}
};


// Update checkbox in main menu
// (needs to come after the menu definition)
void update_menu_item(const char* label, bool value) {
	Fl_Menu_Item *k = main_menu_definition;
	while(k!=0) {
		if (k->label()!=0 && strcmp(k->label(),label)==0) break;
		k++;
	}
	if (k!=0) {
		if (value) k->set(); else k->clear();
	}
}


// Context menu - shown on right click in view (see context_cb())
Fl_Menu_Item context_menu_definition[] = {
	{N_("&Open"),		0,	open_cb,},
	{N_("&View"),		0,	open_cb,	0, FL_MENU_INVISIBLE},
	{N_("&Edit"),		0,	fileedit_cb,	0, FL_MENU_INVISIBLE},
	{N_("Pri&nt"),		0,	fileprint_cb,	0, FL_MENU_INVISIBLE},
	{N_("&Execute"),		0,	fileexec_cb,	0, FL_MENU_INVISIBLE},
	{N_("Open &with..."),	0,	openwith_cb,	0, FL_MENU_DIVIDER},
	{N_("&Cut"),		0,	cut_cb},
	{N_("Co&py"),		0,	copy_cb},
	{N_("Pa&ste"),		0,	paste_cb},
	{N_("&Delete"),		0,	delete_cb,	0, FL_MENU_DIVIDER},
	{N_("P&roperties..."),	0,	props_cb},
	{0}
};


// Right click - show context menu
void context_cb(Fl_Widget*, void*) {
	const char* path = view->path(view->get_focus());

	// Empty space below or between the files: there is no file to act on, only Paste
	if (!path) {
		for (Fl_Menu_Item *k = context_menu_definition; k->label(); k++) {
			if (k->callback()==paste_cb) k->show(); else k->hide();
		}
		context_menu->popup();
		context_menu->value(-1);
		return;
	}

	mime_resolver.set(path);
	int actions = mailcap_actions(mime_resolver.type().c_str());

	// Update context menu to show only options relevant to this file type
	Fl_Menu_Item *k = context_menu_definition;
	while(k->label()!=0) {
		k->show();
		if (k->label()!=0 && strcmp(k->label(),_("&Open"))==0) {
			if (actions&MAILCAP_EDIT) k->hide(); else k->show();
		}
		if (k->label()!=0 && (strcmp(k->label(),_("&View"))==0 || strcmp(k->label(),_("&Edit"))==0)) {
			if (actions&MAILCAP_EDIT) k->show(); else k->hide();
		}
		if (k->label()!=0 && strcmp(k->label(),_("Pri&nt"))==0) {
			if (actions&MAILCAP_PRINT) k->show(); else k->hide();
		}
		if (k->label()!=0 && strcmp(k->label(),_("&Execute"))==0) {
			if (access(path, X_OK) == 0) k->show(); else k->hide();
		}
		k++;
	}

	context_menu->popup();
	context_menu->value(-1);
}


/*-----------------------------------------------------------------
	Toolbar: the same actions as the menus
-------------------------------------------------------------------*/

void up_cb(Fl_Widget*, void*) { loaddir((current_dir + "..").c_str()); }
void home_cb(Fl_Widget*, void*) { loaddir(edelib::dir_home().c_str()); }

// the menu toggles its own check marks; from the toolbar they are set by hand
void tree_button_cb(Fl_Widget*, void*) {
	showtree_cb(nullptr, nullptr);
	update_menu_item(_("Directory &tree"), showtree);
}
void hidden_button_cb(Fl_Widget*, void*) {
	showhidden_cb(nullptr, nullptr);
	update_menu_item(_("&Hidden files"), showhidden);
}

static void build_toolbar() {
	auto* bar = new edelib::ToolBar(0, menubar_height, default_window_width);
	bar->add("go-up", _("Go to the parent folder"), up_cb);
	bar->add("go-home", _("Go to the home folder"), home_cb);
	bar->add("view-refresh", _("Refresh"), refresh_cb);
	bar->gap();
	bar->add("edit-cut", _("Cut"), cut_cb);
	bar->add("edit-copy", _("Copy"), copy_cb);
	bar->add("edit-paste", _("Paste"), paste_cb);
	bar->add("edit-delete", _("Delete"), delete_cb);
	bar->gap();
	bar->add("view-list-icons", _("Icon view"), iconsview_cb);
	bar->add("view-list-details", _("Detailed list"), listview_cb);
	bar->add("view-list-tree", _("Show or hide the directory tree"), tree_button_cb);
	bar->add("view-hidden", _("Show or hide hidden files"), hidden_button_cb);
	bar->finish();
}


/*-----------------------------------------------------------------
	main()
-------------------------------------------------------------------*/

// Parser for Fl::args()
int parsecmd(int argc, char**argv, int &index) {
	if ((strcmp(argv[index],"-ic")==0) || (strcmp(argv[index],"-icons")==0)) {
//		edelib::IconTheme::init(argv[++index]);
		index += 2;
		return 1;
	}
	return 0;
}

// Main program
extern int FL_NORMAL_SIZE;
int main (int argc, char **argv) {

	// Answers "--version" before any window is opened
	EDE_APPLICATION("ede-files");

	// Parse command line - this must come first
	int unknown=0;
	Fl::args(argc,argv,unknown,parsecmd);
	if (unknown==argc)
		current_dir = edelib::dir_home();
	else {
		if (strcmp(argv[unknown],"--help")==0) {
			printf(_("ede-files - EDE File Manager\nPart of Equinox Desktop Environment (EDE).\nCopyright (c) 2000-2007 EDE Authors.\n\nThis program is licenced under terms of the\nGNU General Public Licence version 2 or newer.\nSee COPYING for details.\n\n"));
			printf(_("Usage:\n\tede-files [OPTIONS] [PATH]\n\tede-files --open FILE\n\n"));
			printf(_("Options:\n -ic[ons] icon theme\n%s\n"),Fl::help);
			return 1;
		}
		current_dir = argv[unknown];
	}

	// "--open FILE": open one file as a double click would, with no file manager window
	// (the desktop uses it for its file icons)
	if (unknown+1 < argc && strcmp(argv[unknown],"--open")==0) {
		struct stat st;
		if (stat(argv[unknown+1], &st) == 0 && !S_ISDIR(st.st_mode)) {
			ow = new OpenWith();
			file_open(argv[unknown+1], MAILCAP_VIEW);
			Fl::run(); // only as long as the "Open with" dialog is shown
			return 0;
		}
		current_dir = argv[unknown+1];
	}

	edelib::DirWatch::init();
	edelib::DirWatch::callback(directory_change_cb);
	// Let other components know if we have notify
	if (edelib::DirWatch::notifier() == edelib::DW_NONE)
		notify_available=false;
	else
		notify_available=true;

FL_NORMAL_SIZE=12;
//fl_message_font(FL_HELVETICA, 12);

	// Main GUI design
	win = new FilesWindow(default_window_width, default_window_height);


	win->begin();
		main_menu = new Fl_Menu_Bar(0,0,default_window_width,menubar_height);
		ede_translate_menu(main_menu_definition);
		main_menu->menu(main_menu_definition);

		build_toolbar();

		location_bar = new Fl_Group(0, bars_height, default_window_width, location_bar_height);
		location_bar->begin();
			location_input = new My_File_Input(70, bars_height+2, default_window_width-200, location_bar_height-5, _("L&ocation:"));
			location_input->align(FL_ALIGN_LEFT);
			location_input->callback(location_input_cb);
			location_input->when(FL_WHEN_ENTER_KEY_CHANGED);
		location_bar->end();
		location_bar->box(FL_UP_BOX);
		location_bar->resizable(location_input);

		tile = new Fl_Tile(0, bars_height+location_bar_height, default_window_width, default_window_height-bars_height-location_bar_height-statusbar_height);
		tile->begin();
			dirtree = new DirTree(0, bars_height+location_bar_height, default_tree_width, default_window_height-bars_height-location_bar_height-statusbar_height);
			dirtree->when(FL_WHEN_ENTER_KEY_ALWAYS|FL_WHEN_RELEASE_ALWAYS);
			dirtree->callback(tree_cb);

			view = new FileView(150, bars_height+location_bar_height, default_window_width-default_tree_width, default_window_height-bars_height-location_bar_height-statusbar_height);
			view->callback(open_cb);
			// callbacks for file ops
			view->rename_callback(do_rename);
			view->paste_callback(do_paste);
			view->context_callback(context_cb);
		tile->end();

		// Status bar group
		Fl_Group *sbgroup = new Fl_Group(0, default_window_height-statusbar_height, default_window_width, statusbar_height);
			statusbar = new Fl_Box(2, default_window_height-statusbar_height+2, //statusbar_width,
			default_window_width-4, statusbar_height-4);
			statusbar->box(FL_DOWN_BOX);
			statusbar->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE|FL_ALIGN_CLIP);
			statusbar->label(_("ede-files is starting..."));
		sbgroup->end();
		sbgroup->resizable(statusbar);

		context_menu = new Fl_Menu_Button (0,0,0,0);
		context_menu->type(Fl_Menu_Button::POPUP3);
		ede_translate_menu(context_menu_definition);
		context_menu->menu(context_menu_definition);
		context_menu->box(FL_NO_BOX);

	win->end();
	win->resizable(tile);
//	win->resizable(view);

	// The window icon on Wayland comes from ede-files.desktop (app_id = program name)

	// We need to init dirtree before loading anything into it
	dirtree->init();
	dirtree->show_hidden(showhidden);
	dirtree->ignore_case(ignorecase);

	ow = new OpenWith();

	// Read user preferences
	load_preferences();

	//Fl::visual(FL_DOUBLE|FL_INDEX); // see Fl_Double_Window docs
	semaphore=false; // semaphore for loaddir

	win->show(argc,argv);
	view->take_focus();
	loaddir(current_dir.c_str());

	// Main event loop
	Fl::run();

	// Cleanup and shutdowns
	edelib::DirWatch::shutdown();
	save_preferences();

	return 0;
}
