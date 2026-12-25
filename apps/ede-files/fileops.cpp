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

// This file implements various operations with files (copy, delete...)
// NOT TO BE CONFUSED WITH edelib::File.h !!!
// Functions here usually call stuff from File.h, but also update
// ede-files interface, display warnings to user etc.

#include <filesystem>
#include <memory>
#include <string_view>
#include <unistd.h>
#include <vector>
#include "fileops.h"

#include <sys/stat.h>

#include <FL/Fl_Window.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/filename.H>

#include <edelib/Util.h>
#include <edelib/Nls.h>
#include <string>
#include <edelib/StrUtil.h>
#include <edelib/MimeType.h>
#include <edelib/MessageBox.h>
#include <edelib/ToolBar.h>
#include <edelib/Handle.h>


#include "EDE_FileView.h"
#include "Util.h"
#include "fsops.h"


Fl_Progress* cut_copy_progress;
bool stop_now;
bool overwrite_all, skip_all;

enum OperationType_ { // Stop idiotic warnings from gcc (anonymous enum in global scope)
	CUT,
	COPY,
	ASK 
} operation = ASK;



// --------------------------------------------------------------------------------------------
//    ede_choice_alert() - display choice with alert icon.
//    First parameter is message text, followed by variable number of buttons. Last button 
//    always must be 0! Return value is sequence number of the button pressed, or -1 on window 
//    close.
//    Note that function doesn't support text formatting.
// --------------------------------------------------------------------------------------------


#include <stdarg.h>

int ede_choice_alert(const char*msg, ...) {
	va_list ap;
	edelib::MessageBox mb;

	va_start(ap, msg); {
		char *btn;
		while ((btn = va_arg(ap, char*))) {
			mb.add_button(btn);
fprintf (stderr, "Add button: '%s'\n", btn);
		}
	}
	va_end(ap);

	mb.set_text(msg);
	mb.set_theme_icon(MSGBOX_ICON_WARNING); // specified in edelib/MessageBox.h

	mb.set_modal();
	return mb.run();
}



// ----------------------------------------------
//    Some helper functions
// ----------------------------------------------

// is last character a / (avoid calling stat)?
static bool my_isdir(std::string_view path) {
	return path.ends_with('/');
}

// wrapper around fl_filename_name() that also works with directories
std::string my_filename_name(const char* path) {
	std::string copy = path;
	if (my_isdir(copy)) copy.pop_back();
	return fl_filename_name(copy.c_str());
}

// opposite to fl_filename_name(), returns the first part of path (a.k.a. directory)
static std::string my_filename_dir(const char* path) {
	const std::string_view full = path;
	const std::string name = my_filename_name(path);
	return std::string(full.substr(0, full.size() - name.size() - (my_isdir(full) ? 1 : 0)));
}



// Execute cut or copy operation from GUI (this actually does nothing
// on the filesystem, just store list of files in buffer and mark operation; files
// will be copied or moved when do_paste is called)
void do_cut_copy(bool m_copy) {
	int num = view->size();
	if (m_copy) operation = COPY; else operation = CUT;

	std::string buf;

	// Add selected files to buffer and optionally grey icons (for cut effect)
	int nselected=0;
	for (int i=1; i<=num; i++) {
		view->ungray(i);
		if (view->selected(i)==1) {
			const std::string_view p = view->path(i);
			if (p.ends_with("/..")) {
				// Can't cut/copy the Up button ("..")
				return;
			}
			buf.append("file://").append(p).append("\r\n");
			if (operation == CUT) view->gray(i);
			nselected++;
		}
	}
	if (nselected==0) { //nothing selected, use the focused item
		const char* p = view->path(view->get_focus());
		if (!p || std::string_view(p).ends_with("/..")) return;
		buf.append("file://").append(p).append("\r\n");
		nselected=1;
	}

	Fl::copy(buf.c_str(),buf.size(),1); // use clipboard

	// Deselect all and restore focus
	int focused = view->get_focus();
	for (int i=1; i<=num; i++)
		if (view->selected(i)) view->select(i,0);
	view->set_focus(focused);

	// Update statusbar
	if (m_copy)
		statusbar->copy_label(tsprintf(_("Selected %d items for copying"), nselected).c_str());
	else
		statusbar->copy_label(tsprintf(_("Selected %d items for moving"), nselected).c_str());
	// TODO: add total selected size? would require a stat on each file + expanding directories
}


// Copy single file on filesystem. Returns false if operation failed and process should be stopped

// Note that at this point directories should be expanded into subdirectories and files,
// so when "copying" a directory we actually mean creating a new directory with same properties
bool my_copy(const char* src, const char* dest, bool& copied) {
	copied = false;

	// this shouldn't happen
	if (strcmp(src,dest)==0)
		return true;

	// This case is already checked in do_paste() so it shouldn't happen here
	if ((access(dest, F_OK) == 0))
		return true;

	// ask whether to go on with the other files after a failure
	auto go_on = [](const std::string& message) {
		return ede_choice_alert(message.c_str(), _("&Stop"), _("&Continue"), 0) == 1;
	};

	if (my_isdir(src)) {
		// try to preserve permissions
		// FIXME: this is not entirely cross-platform (due to different headers on *BSD)
		struct stat buf;
		const mode_t mode = stat(src,&buf)==0 ? buf.st_mode : 0777;
		if (mkdir (dest, mode)==0)
			return true; // success

		return go_on(tsprintf(_("Cannot create directory %s (%s)"),dest,strerror(errno)));
	}

	std::error_code ec;

	if ( !(access(src, R_OK) == 0) )
		return go_on(tsprintf(_("Cannot read file\n\t%s\n%s"),src,strerror(errno)));

	// file_test(dest, FILE_TEST_IS_WRITEABLE) is false if dest doesn't exist
	if ((access(dest, F_OK) == 0) && (access(dest, W_OK) != 0))
		// this is redundant ATM cause dest is removed in do_paste()
		return go_on(tsprintf(_("You don't have permission to overwrite file\n\t%s"),dest));

	const std::string dir = my_filename_dir(dest);
	if (!std::filesystem::is_directory(dir, ec))
		// Shouldn't happen, unless someone is deleting stuff behind our back
		return go_on(tsprintf(_("Directory\n\t%s\ndoesn't exist."), dir.c_str()));

	if (!(access(dest, F_OK) == 0) && (access(dir.c_str(), W_OK) != 0))
		return go_on(tsprintf(_("Cannot create file in directory\n\t%s\nYou don't have permission."), dir.c_str()));

	// std::filesystem::copy_file() is not used because we want to call Fl::check()
	// periodically so the user can stop copying

	// This should already be checked by file_readable and file_writeable
	edelib::FileHandle fold(fopen(src, "rb"));
	if (!fold)
		return go_on(tsprintf(_("Cannot read file\n\t%s\n%s"), src, strerror(errno)));

	edelib::FileHandle fnew(fopen(dest, "wb"));
	if (!fnew)
		return go_on(tsprintf(_("Cannot create file\n\t%s\n%s"), dest, strerror(errno)));

	char block[4096];
	size_t got;
	while ((got = fread(block, 1, sizeof(block), fold.get())) > 0) {
		if (fwrite(block, 1, got, fnew.get()) != got)
			break;

		// Update interface
		Fl::check();

		if (stop_now) {
			edelib::alert(_("Copying interrupted!\nFile %s is only half-copied and probably incorrect."), my_filename_name(dest).c_str());
			break; 
		}
	}

	// This is probably a filesystem error (such as ejected disk or bad sector)
	const bool read_error = ferror(fold.get()) != 0;
	const bool write_error = ferror(fnew.get()) != 0 || fclose(fnew.release()) != 0;

	if (read_error)
		return go_on(tsprintf(_("Error while reading file\n\t%s\n%s"), src, strerror(errno)));
	if (write_error)
		return go_on(tsprintf(_("Error while writing file\n\t%s\n%s"), dest, strerror(errno)));

	// attempt to preserve permissions - if it fails, we don't care
	// FIXME: this is not entirely cross-platform (due to different headers on *BSD)
	struct stat buf;
	if (stat(src,&buf)==0)
		chmod (dest, buf.st_mode);

	copied = !stop_now;
	return true;
}


// Lists what has to be copied, moved or deleted. Returns false if the user pressed Stop.
static bool expand_dirs(const std::string& src, std::vector<std::string>& list, Walk walk = {}) {
	walk.go_on = [] {
		Fl::check(); // update gui
		return !stop_now;
	};
	return list_tree(src, walk, list);
}



// Delete currently selected file(s) and directory(es)
void do_delete() {
	// TODO: Add a progress bar??? 
	// Delete is, in my experience, *very* fast (don't know why Konqueror takes so long)

	// Count all selected items, expanding directories as neccessary
	std::vector<std::string> files_list;

	for (int i=1; i<=view->size(); i++)
		// never the ".." entry: it would delete the parent folder
		if (view->selected(i)==1 && !std::string_view(view->path(i)).ends_with("/.."))
			expand_dirs(view->path(i), files_list);

	if (files_list.empty()) { //nothing selected, use the focused item
		const char* focused = view->path(view->get_focus());
		if (!focused || std::string_view(focused).ends_with("/..")) return;
		expand_dirs(focused, files_list);
	}

	// Issue a warning
	std::string question;
	if (files_list.size()==1 && my_isdir(files_list[0]))
		question = tsprintf(_("Are you sure that you want to delete directory\n\t%s\nincluding everything in it?"), files_list[0].c_str());
	else if (files_list.size()==1)
		question = tsprintf(_("Are you sure that you want to delete file %s ?"), my_filename_name(files_list[0].c_str()).c_str());
	else
		question = tsprintf(_("Are you sure that you want to delete %d files and directories?"), (int)files_list.size());

	if (ede_choice_alert(question.c_str(), _("Do&n't delete"), _("&Delete"), 0) != 1)
		return;

	remove_listed(files_list, [](const std::string& path, bool directory, int error) {
		edelib::alert(directory ? _("Couldn't delete directory\n\t%s\n%s") : _("Couldn't delete file\n\t%s\n%s"),
		              path.c_str(), strerror(error));
	});

	// refresh directory listing - optimized
	// if notify is available, it will do it for us
	if (!notify_available) {
		for (int i=view->size(); i>=1; i--)
			for (const std::string& file : files_list)
				// a link to a directory is listed without the '/' the view shows
				if (file == view->path(i) || file + '/' == view->path(i)) {
					view->remove(i);
					break;
				}
	}
}


// Rename the file that has focus to the given name 'newname'
void do_rename(const char* newname) {
	const char* path = view->path(view->get_focus());
	if (!path) return;
	const bool is_dir = my_isdir(path);
	const std::string oldname = my_filename_name(path); // get filename

	const std::string oldpath = current_dir + oldname + (is_dir ? "/" : "");
	const std::string newpath = current_dir + newname + (is_dir ? "/" : "");
	
	if ((access(newpath.c_str(), F_OK) == 0))
		edelib::alert(_("Filename already in use: %s"), newname);
	else if (::rename(oldpath.c_str(),newpath.c_str()) != 0)
		edelib::alert(_("Rename %s to %s failed!"), oldname.c_str(), newname);
	else 
		if (!notify_available) view->update_path(oldpath.c_str(),newpath.c_str());
}


// Callback for Stop button on progress window (created in do_paste())
void stop_copying_cb(Fl_Widget*,void* v) {
	stop_now=true;
	// Let's inform user that we're stopping...
	Fl_Box* caption = (Fl_Box*)v;
	caption->label(_("Stopping..."));
	caption->redraw();
	caption->parent()->redraw();
}



// Execute paste - this will copy or move files based on chosen operation

// FIXME: if user cuts some files, then does dnd from another window,
// do_paste() will assume operation==CUT and won't ask the user!
// - Konqueror handles this by inventing a different mimetype for non-dnd buffer
// - Nautilus has the same bug!

// The paths in the pasted text: one per line, plain or as file:// URIs
static std::vector<std::string> pasted_paths(std::string_view text) {
	std::vector<std::string> paths;
	while (!text.empty()) {
		const auto end = text.find('\n');
		std::string_view line = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end+1);

		if (line.ends_with('\r')) line.remove_suffix(1);
		if (line.starts_with("file://")) line.remove_prefix(7);
		if (line.size()<2) continue;

		std::string path(line);
		// All directories must end in /
		if (fl_filename_isdir(path.c_str()) && !my_isdir(path))
			path += '/';
		paths.push_back(std::move(path));
	}
	return paths;
}

static void paste_files(const std::string& to) {
	const std::string_view text = Fl::event_text() ? Fl::event_text() : "";
	if (text.find('/') == std::string_view::npos)
		return; // User is pasting something that isn't files
		// TODO: create a text file?

	const std::vector<std::string> from = pasted_paths(text);
	if (from.empty()) return;
	const int count = from.size();

	// Some sanity checks
	for (const std::string& source : from) {
		// If this window is below others, try to get focus
		win->take_focus();
		if (to==source) {
			// This usually happens accidentally, so statusbar is less annoying
			statusbar->copy_label(tsprintf(_("Can't copy directory %s into itself."), my_filename_name(to.c_str()).c_str()).c_str());
			return;
		}
		if (source.starts_with(to)) {
			const std::string rest = source.substr(to.size());
			const auto slash = rest.find('/');
			if (slash == std::string::npos || slash+1 == rest.size()) {
				statusbar->copy_label(tsprintf(_("File %s is already in directory %s"), rest.c_str(), to.c_str()).c_str());
				return;
			}
		}
	}


	// Resolve operation
	if (operation == ASK) {
		// TODO make a popup menu just like in Konqueror
		std::string question;
		if (count==1 && my_isdir(from[0])) 
			question = tsprintf(_("Copy or move directory\n\t%s\nto directory\n\t%s ?"), from[0].c_str(), to.c_str());
		else if (count==1)
			question = tsprintf(_("Copy or move file %s to directory\n\t%s ?"), fl_filename_name(from[0].c_str()), to.c_str());
		else
			question = tsprintf(_("Copy or move these %d files to directory\n\t%s ?"), count, to.c_str());

		const int c = ede_choice_alert(question.c_str(), _("C&ancel"), _("&Copy"), _("&Move"), 0);
		if (c<1) return;
		if (c==1) operation=COPY; else operation=CUT;
	}

	overwrite_all=false; skip_all=false;
	stop_now=false;

	// srcdir is root directory of from[] array
	const std::string srcdir = my_filename_dir(from[0].c_str());
	if (srcdir==to) {
		// This should never happen cause we already checked it...
		edelib::alert(_("You cannot copy a file onto itself!"));
		return;
	}

	// Draw progress dialog
	Fl_Group::current(nullptr);
	auto progress_window = std::make_unique<Fl_Window>(350,150);
	if (operation == COPY)
		progress_window->label(_("Copying files"));
	else
		progress_window->label(_("Moving files"));

	progress_window->set_modal();
	progress_window->begin();
	Fl_Box* caption = new Fl_Box(20,20,310,25, _("Counting files in directories"));
	caption->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
	cut_copy_progress = new Fl_Progress(20,60,310,20);
	Fl_Button* stop_button = new Fl_Button(135,100,80,40, _("&Stop"));
	edelib::button_icon(stop_button, "process-stop");
	stop_button->callback(stop_copying_cb,caption);
	progress_window->end();
	progress_window->show();

	// Set ProgressBar range
	cut_copy_progress->minimum(0);
	cut_copy_progress->maximum(count);
	cut_copy_progress->value(0);

	// Count files in directories
	// A move on the same filesystem is a rename: what has nothing to merge with goes in one
	// piece. Listing what is inside would find it "already there" once its folder had moved.
	const bool rename_only = operation == CUT && same_filesystem(to, from[0]);
	const auto dest_of = [&](const std::string& src) {
		return to + src.substr(std::min(srcdir.size(), src.size()));
	};
	Walk walk;
	walk.follow_links = operation == COPY;
	if (rename_only)
		walk.whole = [&](const std::string& src) { return access(dest_of(src).c_str(), F_OK) != 0; };

	std::vector<std::string> files_list;
	for (int i=0; i<count; i++) {
		if (!stop_now) expand_dirs(from[i], files_list, walk);
		cut_copy_progress->value(i+1);
		Fl::check(); // check to see if user pressed Stop
	}

	if (stop_now) // user pressed stop while counting
		return;

	// Now copying those files
	const int list_size = files_list.size();
	cut_copy_progress->minimum(0);
	cut_copy_progress->maximum(list_size);
	cut_copy_progress->value(0);

	// This list is used for updating mimetypes after the copying is finished
	std::vector<std::unique_ptr<FileItem>> item_list;

	for (int i=0; i<list_size; i++) {
		const std::string& src = files_list[i];

		// Prepare dest filename
		const std::string dest = dest_of(src);

		if (operation == COPY)
			caption->copy_label(tsprintf(_("Copying %d of %d files to %s"), i, list_size, to.c_str()).c_str());
		else
			caption->copy_label(tsprintf(_("Moving %d of %d files to %s"), i, list_size, to.c_str()).c_str());
		caption->redraw();

		if ((access(dest.c_str(), F_OK) == 0)) {

			// if both src and dest are directories, do nothing
			if (my_isdir(src) && my_isdir(dest))
				continue;

			// the same file reached through a link: removing dest would remove src
			std::error_code ec;
			if (std::filesystem::equivalent(src, dest, ec))
				continue;

			// copy file over directory
			// TODO: we will just skip this case because it's "impossible",
			// but maybe there should be another warning
			if (my_isdir(dest))
				continue;
	
			// copy directory over file
			if (my_isdir(src)) {
				int q = ede_choice_alert(tsprintf(_("You're trying to copy directory\n\t%s\nbut there is already a file with this name. What to do?"),dest.c_str()).c_str(), _("&Stop"), _("S&kip directory"), _("&Delete file"), 0);
				if (q < 1) break; 
				else if (q == 1) continue;
				// else q==2 (delete file)

			// copy file over file
			} else {
				int c = -1;
				if (!overwrite_all && !skip_all) 
					c = ede_choice_alert(tsprintf(_("File with name\n\t%s\nalready exists. What to do?"), dest.c_str()).c_str(), _("&Overwrite"), _("Over&write all"), _("&Skip"), _("Skip &all"), 0);

				if (c==1) overwrite_all=true;
				if (c==3) skip_all=true; 
				if (c==2 || (c==-1 && !overwrite_all) || skip_all) continue; // go to next entry

				// At this point c==0 (Overwrite) or overwrite_all == true
			}

			if (unlink(dest.c_str()) != 0) {
				int q = ede_choice_alert(tsprintf(_("Couldn't remove file\n\t%s"),dest.c_str()).c_str(), _("&Stop"), _("&Continue"), 0);
				if (q==1) continue;
				else break;
			}

		// Update interface - add file to list (if we are viewing the destination directory)
		} else if (!notify_available && current_dir==my_filename_dir(dest.c_str())) {
			auto item = std::make_unique<FileItem>();
			item->name = my_filename_name(dest.c_str());
			item->realpath = dest;
			if (my_isdir(dest)) {
				item->icon = "folder";
				item->description = _("Directory");
				// item->name += "/";
			} else {
				item->icon = "unknown";
				item->description = _("Unknown");
			}
			view->add(item.get()); // don't bother with sorting, that would be too complex
			item_list.push_back(std::move(item));
		}

		// Moving on same filesystem is actually rename
		std::error_code ec;
		if (rename_only) {
			// this is extremely fast, user won't have time to click on stop ;)
			if (::rename(src.c_str(), dest.c_str()) != 0)
				edelib::alert(_("Couldn't move\n\t%s\n%s"), src.c_str(), strerror(errno));

		} else if (!my_isdir(src) && std::filesystem::is_symlink(src, ec) &&
		           (operation == CUT || std::filesystem::is_directory(src, ec))) {
			// a moved link stays a link, and so does a copied one that leads back to its folder
			std::filesystem::copy_symlink(src, dest, ec);
			if (ec)
				edelib::alert(_("Couldn't move\n\t%s\n%s"), src.c_str(), ec.message().c_str());
			else if (operation == CUT)
				unlink(src.c_str());

		} else {
			bool copied;
			if (stop_now || !my_copy(src.c_str(), dest.c_str(), copied))
				break;
			// Delete file after moving
			if (operation == CUT && copied && !my_isdir(src)) unlink(src.c_str());
			cut_copy_progress->value(cut_copy_progress->value()+1);
			Fl::check(); // check to see if user pressed Stop
		}
	}

	// Remove the folders that a move left empty (rmdir refuses the others)
	if (operation == CUT && !stop_now)
		for (auto src = files_list.rbegin(); src != files_list.rend(); ++src) {
			std::error_code ec;
			if (my_isdir(*src) && std::filesystem::is_directory(dest_of(*src), ec))
				rmdir(src->c_str());
		}
	progress_window->hide();

	if (stop_now) { // User pressed Stop but we don't know when, so we'll just reload
		loaddir(current_dir.c_str());
		return;
	}

	// -- Update interface in a smart way - but only if there is no notify
	if (!notify_available) {

		// Remove cutted files
		if (operation == CUT)
			for (const std::string& source : from)
				for (int j=view->size(); j>=1; j--)
					if (source==view->path(j))
						view->remove(j);

		// Update mimetypes for pasted files
		for (const auto& item : item_list) {
			struct stat buf;
			if (stat(item->realpath.c_str(),&buf)) continue;
			item->date = nice_time(buf.st_mtime);
			item->permissions = ""; // todo
			if (item->description != _("Directory")) {
				item->size = nice_size(buf.st_size);
				edelib::MimeType mt;
				mt.set(item->realpath.c_str());
				std::string desc = mt.comment();
				// First letter of desc should be upper case:
				if (desc.length()>0 && desc[0]>='a' && desc[0]<='z') desc[0] = desc[0]-'a'+'A';
				const std::string icon = mt.icon_name();
				if (desc != "") item->description = desc;
				if (icon != "") item->icon = icon;
				Fl::check();
			}
			view->update(item.get());
		}

	} // if (!notify_available)...

	// Select the just pasted files (they're at the bottom)
	if (!item_list.empty()) {
		view->redraw();
		for (int i=view->size(),j=0; j<(int)item_list.size(); i--,j++)
			view->select(i,1);
	}
}

void do_paste(const char* t) {
	const std::string to = (!t || !fl_filename_isdir(t) || std::string_view(t).ends_with("/..")) ? current_dir : t;

	paste_files(to);

	// Set operation for future dnd; do_cut_copy() will change this if
	// classic cut or copy is used
	operation=ASK;
}
