// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-archive: the archive manager of EDE (view, extract and create), a front end of bsdtar
// and 7z.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <unistd.h>

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Multi_Browser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/fl_ask.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>

#include "archive.h"
#include "job.h"

namespace fs = std::filesystem;

namespace {

constexpr int WIDTH = 660, HEIGHT = 460, MENU_H = 25, BAR_H = 32, STATUS_H = 30;

arc::Tools tools;
edelib::Window *win;
Fl_Menu_Bar *menu;
Fl_Button *new_button, *open_button, *extract_button, *up_button, *cancel_button;
Fl_Box *folder_box, *status_box;
Fl_Multi_Browser *browser;

// the open archive
std::string file_path;
std::vector<arc::Entry> entries;
arc::Tool list_tool = arc::Tool::BSDTAR;
std::string password, folder;  // 'folder' is the one shown, "" for the top

struct Row {
	std::string name, path;
	bool folder = false;
	const arc::Entry *entry = nullptr;  // none for a folder that the archive does not name
};
std::vector<Row> rows;

// the command that is running
arc::Job job;
std::function<void(const arc::Result &)> finished;
std::string work_folder, list_file;  // removed when the job is over or given up

// ---- helpers ----

// FLTK labels read '@' as a symbol
std::string label_text(const std::string &text) {
	std::string ret;
	for (char c : text) {
		ret += c;
		if (c == '@') ret += '@';
	}
	return ret;
}

std::string shown(const std::string &text) { return label_text(arc::printable(text)); }

std::string file_name(const std::string &path) { return fs::path(path).filename().string(); }

std::string size_text(uint64_t size) {
	char text[32];
	double v = static_cast<double>(size);
	const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
	int u = 0;
	while (v >= 1024 && u < 4) v /= 1024, u++;
	std::snprintf(text, sizeof(text), u ? "%.1f %s" : "%.0f %s", v, units[u]);
	return text;
}

std::string first_lines(const std::string &text) {
	std::string ret;
	int lines = 0;
	size_t start = 0;
	while (start < text.size() && lines < 6 && ret.size() < 600) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos) end = text.size();
		const std::string line = text.substr(start, std::min<size_t>(end - start, 200));
		if (!line.empty()) {
			ret += shown(line) + "\n";
			lines++;
		}
		start = end + 1;
	}
	return ret;
}

bool have_tool(arc::Tool tool) {
	return !(tool == arc::Tool::BSDTAR ? tools.bsdtar : tools.sevenzip).empty();
}

void clean_work() {
	if (!work_folder.empty()) arc::remove_tree(work_folder);
	if (!list_file.empty()) unlink(list_file.c_str());
	work_folder.clear();
	list_file.clear();
}

std::string make_folder(const std::string &inside) {
	std::string pattern = inside + "/.ede-archive-XXXXXX";
	return mkdtemp(pattern.data()) ? pattern : std::string();
}

// ---- what is on screen ----

void update() {
	const bool open = !file_path.empty(), busy = job.running();
	auto enable = [](Fl_Widget *w, bool on) {
		if (on) w->activate();
		else w->deactivate();
	};
	enable(menu, !busy);
	enable(new_button, !busy && !arc::writable_formats(tools).empty());
	enable(open_button, !busy);
	enable(extract_button, !busy && open && !entries.empty());
	enable(up_button, !busy && !folder.empty());
	enable(browser, !busy);
	if (busy) cancel_button->show();
	else cancel_button->hide();
}

void status(const std::string &text) { status_box->copy_label(text.c_str()); }

// the number of files and their size
void count_status() {
	size_t files = 0, unsafe = 0;
	uint64_t total = 0;
	for (const arc::Entry &e : entries) {
		if (!arc::safe_path(e.path)) unsafe++;
		else if (!e.folder) files++, total += e.size;
	}
	char text[160];
	std::snprintf(text, sizeof(text), _("Files: %d, %s"), static_cast<int>(files), size_text(total).c_str());
	std::string all = text;
	if (unsafe) {
		std::snprintf(text, sizeof(text), _("Not shown, with unsafe names: %d"), static_cast<int>(unsafe));
		all += std::string(". ") + text;
	}
	status(all);
}

void show_folder(const std::string &to) {
	folder = to;
	std::map<std::string, Row> here;  // by name
	const std::string prefix = folder.empty() ? "" : folder + "/";
	for (const arc::Entry &e : entries) {
		if (!arc::safe_path(e.path) || e.path.size() <= prefix.size() || e.path.compare(0, prefix.size(), prefix) != 0)
			continue;
		const size_t slash = e.path.find('/', prefix.size());
		const std::string name = e.path.substr(prefix.size(), slash == std::string::npos ? slash : slash - prefix.size());
		if (name.empty()) continue;
		Row &row = here[name];
		row.name = name;
		row.path = prefix + name;
		if (slash != std::string::npos) {
			row.folder = true;
		} else {
			row.folder = row.folder || e.folder;
			row.entry = &e;
		}
	}
	rows.clear();
	for (auto &[name, row] : here) rows.push_back(row);
	std::stable_partition(rows.begin(), rows.end(), [](const Row &r) { return r.folder; });
	browser->clear();
	for (const Row &r : rows) {
		std::string line = arc::printable(r.name) + (r.folder ? "/" : "");
		if (r.entry && r.entry->is_link)
			line += r.entry->link.empty() ? std::string(" (") + _("link") + ")" : " -> " + arc::printable(r.entry->link);
		line += "\t";
		if (r.entry && !r.folder) line += size_text(r.entry->size);
		line += "\t";
		if (r.entry) line += arc::printable(r.entry->date);
		browser->add(line.c_str());
	}
	browser->topline(1);
	folder_box->copy_label(file_path.empty() ? "" : ("/" + shown(folder)).c_str());
	win->redraw();
	update();
}

// ---- running commands ----

void poll_cb(void *) {
	arc::Result result;
	if (!job.poll(result)) {
		if (job.running()) Fl::repeat_timeout(0.01, poll_cb);
		return;
	}
	auto then = std::move(finished);
	finished = nullptr;
	update();
	if (then) then(result);
}

void start(const arc::Command &command, const std::string &doing, std::function<void(const arc::Result &)> then) {
	if (!job.start(command)) {
		clean_work();
		edelib::alert(_("Can't run %s."), command.argv.empty() ? "?" : command.argv[0].c_str());
		return;
	}
	finished = std::move(then);
	status(doing);
	update();
	Fl::add_timeout(0.01, poll_cb);
}

void cancel_cb(Fl_Widget *, void *) {
	if (!job.running()) return;
	Fl::remove_timeout(poll_cb);
	job.cancel();
	finished = nullptr;
	clean_work();
	status(_("Cancelled."));
	update();
}

bool ask_password(const std::string &file, bool wrong, std::string &out) {
	const std::string prompt = wrong ? std::string(_("Wrong password. Try again:"))
	                                 : std::string(_("This archive needs a password:")) + "\n" + shown(file_name(file));
	const char *typed = fl_password("%s", "", prompt.c_str());
	if (!typed) return false;
	out = typed;
	return true;
}

// ---- opening ----

void list_archive(const std::string &path, arc::Tool tool, const std::string &pass, bool other_tried) {
	start(arc::list_command(tools, tool, path, pass), _("Reading..."), [=](const arc::Result &r) {
		if (!r.ok) {
			const arc::Tool other = tool == arc::Tool::BSDTAR ? arc::Tool::SEVENZIP : arc::Tool::BSDTAR;
			std::string typed;
			if (r.needs_password && tool == arc::Tool::SEVENZIP) {
				if (file_path.empty()) status("");
				else count_status();
				if (ask_password(path, !pass.empty(), typed)) list_archive(path, tool, typed, other_tried);
				else status("");
				return;
			}
			if (!other_tried && have_tool(other)) {
				list_archive(path, other, "", true);
				return;
			}
			if (file_path.empty()) status("");
			else count_status();
			if (r.needs_password)
				edelib::alert(_("This archive is encrypted: 7z is needed to read it, and it is not installed."));
			else
				edelib::alert(_("Can't open the archive %s\n%s"), shown(path).c_str(), first_lines(r.errors).c_str());
			return;
		}
		file_path = path;
		list_tool = tool;
		password = pass;
		entries = tool == arc::Tool::BSDTAR ? arc::parse_bsdtar(r.output) : arc::parse_sevenzip(r.output);
		// some compressed single files have no name inside
		const std::string name = file_name(path);
		if (entries.empty() && tool == arc::Tool::SEVENZIP && !arc::prefers_sevenzip(name) && arc::stem(name) != name) {
			arc::Entry e;
			e.stored = e.path = arc::stem(name);
			entries.push_back(e);
		}
		win->copy_label((arc::printable(name) + " - " + _("Archive Manager")).c_str());
		show_folder("");
		count_status();
		browser->take_focus();
	});
}

void open_archive(const std::string &path) {
	if (job.running()) return;
	std::error_code ec;
	const std::string full = fs::absolute(path, ec).string();
	if (ec || !fs::is_regular_file(full, ec)) {
		edelib::alert(_("This is not a file:\n%s"), shown(path).c_str());
		return;
	}
	arc::Tool tool = arc::prefers_sevenzip(full) ? arc::Tool::SEVENZIP : arc::Tool::BSDTAR;
	bool only = false;
	if (!have_tool(tool)) {
		tool = tool == arc::Tool::BSDTAR ? arc::Tool::SEVENZIP : arc::Tool::BSDTAR;
		only = true;
	}
	if (!have_tool(tool)) {
		edelib::alert(_("Neither bsdtar (libarchive-tools) nor 7z is installed."));
		return;
	}
	list_archive(full, tool, "", only);
}

// ---- extracting ----

struct Extraction {
	std::vector<std::string> members;  // empty: all
	std::string destination, inside;   // 'inside': the folder of the archive whose items are wanted
	std::string password;
	arc::Tool tool = arc::Tool::BSDTAR;
	bool other_tried = false;
};

void run_extraction(Extraction x);

// What was extracted goes to its place, asking before anything is replaced
void put_in_place(const Extraction &x) {
	const std::string from = x.inside.empty() ? work_folder : work_folder + "/" + x.inside;
	std::error_code ec;
	if (!fs::is_directory(fs::symlink_status(from, ec))) {
		clean_work();
		status("");
		edelib::alert(_("Nothing was extracted."));
		return;
	}
	arc::Existing existing = arc::Existing::KEEP_BOTH;
	const std::vector<std::string> found = arc::conflicts(from, x.destination);
	if (!found.empty()) {
		char text[200];
		std::snprintf(text, sizeof(text), _("Some files are there already (%d), for example:"),
		              static_cast<int>(found.size()));
		const std::string message = std::string(text) + "\n" + shown(found.front());
		const int choice = fl_choice("%s", _("Cancel"), _("Keep both"), _("Replace"), message.c_str());
		if (choice == 0) {
			clean_work();
			status(_("Cancelled."));
			return;
		}
		if (choice == 2) existing = arc::Existing::REPLACE;
	}
	const std::vector<std::string> failed = arc::merge(from, x.destination, existing);
	clean_work();
	if (!failed.empty()) {
		status("");
		edelib::alert(_("These files could not be put in place:\n%s"), shown(failed.front()).c_str());
		return;
	}
	status(std::string(_("Extracted to")) + " " + arc::printable(x.destination));
}

// 7z does not get to create links: what it lets through differs from one version to another
int leave_links_out(std::string &path) {
	std::string names;
	int count = 0;
	for (const arc::Entry &e : entries)
		if (e.is_link && e.stored.find('\n') == std::string::npos) names += e.stored + "\n", count++;
	if (!count) return 0;
	char pattern[] = "/tmp/ede-archive-XXXXXX";
	const int fd = mkstemp(pattern);
	if (fd < 0) return -1;
	const bool ok = write(fd, names.data(), names.size()) == static_cast<ssize_t>(names.size());
	close(fd);
	path = pattern;
	return ok ? count : -1;
}

void run_extraction(Extraction x) {
	std::error_code ec;
	if (!fs::is_directory(x.destination, ec) && !fs::create_directories(x.destination, ec)) {
		edelib::alert(_("Can't write in the folder %s"), shown(x.destination).c_str());
		return;
	}
	work_folder = make_folder(x.destination);
	if (work_folder.empty()) {
		edelib::alert(_("Can't write in the folder %s"), shown(x.destination).c_str());
		return;
	}
	int links = 0;
	if (x.tool == arc::Tool::SEVENZIP && (links = leave_links_out(list_file)) < 0) {
		clean_work();
		edelib::alert(_("Can't write a temporary file."));
		return;
	}
	const arc::Command c =
		arc::extract_command(tools, x.tool, file_path, work_folder, x.members, x.password, list_file);
	start(c, _("Extracting..."), [x, links](const arc::Result &r) mutable {
		if (!list_file.empty()) unlink(list_file.c_str());
		list_file.clear();
		if (r.ok) {
			put_in_place(x);
			if (links > 0) {
				char text[160];
				std::snprintf(text, sizeof(text), _("Links of an encrypted archive are not extracted (%d)."), links);
				edelib::message("%s", text);
			}
			return;
		}
		if (r.needs_password && have_tool(arc::Tool::SEVENZIP)) {
			clean_work();
			const bool wrong = !x.password.empty();
			x.tool = arc::Tool::SEVENZIP;
			if (ask_password(file_path, wrong, x.password)) run_extraction(x);
			else status("");
			return;
		}
		const arc::Tool other = x.tool == arc::Tool::BSDTAR ? arc::Tool::SEVENZIP : arc::Tool::BSDTAR;
		if (!x.other_tried && x.tool == arc::Tool::BSDTAR && have_tool(other)) {
			clean_work();
			x.tool = other;
			x.other_tried = true;
			run_extraction(x);
			return;
		}
		std::error_code code;
		const bool something = !fs::is_empty(work_folder, code) && !code;
		const std::string message = std::string(_("Not everything could be extracted:")) + "\n" + first_lines(r.errors);
		if (something && fl_choice("%s", _("Discard"), _("Keep what was extracted"), nullptr, message.c_str()) == 1) {
			put_in_place(x);
			return;
		}
		if (!something) edelib::alert("%s", message.c_str());
		clean_work();
		status("");
	});
}

void extract(bool selected_only) {
	if (file_path.empty() || entries.empty() || job.running()) return;
	Extraction x;
	bool encrypted = false;
	for (const arc::Entry &e : entries) encrypted = encrypted || e.encrypted;
	if (selected_only) {
		x.inside = folder;
		for (size_t i = 0; i < rows.size(); i++) {
			if (!browser->selected(static_cast<int>(i) + 1)) continue;
			if (rows[i].entry) {
				x.members.push_back(rows[i].entry->stored);
				continue;
			}
			// a folder that is only in the names of its files
			const std::string prefix = rows[i].path + "/";
			for (const arc::Entry &e : entries)
				if (arc::safe_path(e.path) && e.path.compare(0, prefix.size(), prefix) == 0) x.members.push_back(e.stored);
		}
		if (x.members.empty()) {
			edelib::message(_("Select what to extract first."));
			return;
		}
	}

	Fl_Native_File_Chooser fc;
	fc.title(_("Extract to"));
	fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
	fc.options(Fl_Native_File_Chooser::NEW_FOLDER);
	const std::string parent = fs::path(file_path).parent_path().string();
	fc.directory(parent.c_str());
	if (fc.show() != 0) return;
	x.destination = fc.filename();
	if (x.destination.empty()) return;

	// several things at the top get a folder of their own, so that nothing gets mixed up
	if (!selected_only) {
		std::string top;
		bool several = false;
		for (const arc::Entry &e : entries) {
			if (!arc::safe_path(e.path)) continue;
			const std::string first = e.path.substr(0, e.path.find('/'));
			if (top.empty()) top = first;
			else if (top != first) several = true;
		}
		if (several) {
			const std::string name = arc::stem(file_name(file_path));
			fs::path own = fs::path(x.destination) / name;
			std::error_code ec;
			for (int i = 2; i < 1000 && fs::symlink_status(own, ec).type() != fs::file_type::not_found; i++)
				own = fs::path(x.destination) / (name + " (" + std::to_string(i) + ")");
			x.destination = own.string();
		}
	}

	x.password = password;
	x.tool = list_tool;
	if (encrypted && have_tool(arc::Tool::SEVENZIP)) {
		x.tool = arc::Tool::SEVENZIP;
		if (x.password.empty() && !ask_password(file_path, false, x.password)) return;
	} else if (have_tool(arc::Tool::BSDTAR)) {
		x.tool = arc::Tool::BSDTAR;
	}
	run_extraction(x);
}

// ---- creating ----

// The dialog of a new archive: what goes in, the format and the password
class NewDialog : public edelib::Window {
public:
	std::vector<std::string> sources;
	bool accepted = false;
	Fl_Multi_Browser *list;
	Fl_Choice *format;
	Fl_Secret_Input *secret, *again;
	std::vector<arc::Format> formats;

	NewDialog() : edelib::Window(440, 340, _("New archive")) {
		formats = arc::writable_formats(tools);
		list = new Fl_Multi_Browser(10, 25, 310, 190, _("Files and folders to put in it:"));
		list->align(FL_ALIGN_TOP_LEFT);
		list->format_char(0);
		auto *files = new Fl_Button(330, 25, 100, 25, _("Add files..."));
		files->callback([](Fl_Widget *w, void *) { static_cast<NewDialog *>(w->window())->choose(false); });
		auto *dir = new Fl_Button(330, 55, 100, 25, _("Add folder..."));
		dir->callback([](Fl_Widget *w, void *) { static_cast<NewDialog *>(w->window())->choose(true); });
		auto *del = new Fl_Button(330, 85, 100, 25, _("Remove"));
		del->callback([](Fl_Widget *w, void *) { static_cast<NewDialog *>(w->window())->remove_selected(); });
		format = new Fl_Choice(140, 225, 180, 25, _("Format:"));
		for (const arc::Format &f : formats) format->add(f.extension + 1);
		format->value(0);
		format->callback([](Fl_Widget *w, void *) { static_cast<NewDialog *>(w->window())->format_changed(); });
		secret = new Fl_Secret_Input(140, 255, 180, 25, _("Password:"));
		again = new Fl_Secret_Input(140, 285, 180, 25, _("Repeat it:"));
		auto *cancel = new Fl_Button(330, 270, 100, 25, _("Cancel"));
		cancel->callback([](Fl_Widget *w, void *) { w->window()->hide(); });
		auto *create = new Fl_Button(330, 305, 100, 25, _("Create..."));
		create->callback([](Fl_Widget *w, void *) { static_cast<NewDialog *>(w->window())->accept(); });
		end();
		format_changed();
		set_modal();
	}

	void add_source(const std::string &path) {
		std::error_code ec;
		const std::string full = fs::absolute(path, ec).string();
		if (ec || !fs::exists(fs::symlink_status(full, ec))) return;
		if (std::find(sources.begin(), sources.end(), full) != sources.end()) return;
		sources.push_back(full);
		list->add(arc::printable(full).c_str());
	}

	int handle(int event) override {
		switch (event) {
		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
		case FL_DND_RELEASE: return 1;
		case FL_PASTE: {
			const std::string text(Fl::event_text(), Fl::event_length());
			size_t start = 0;
			while (start < text.size()) {
				size_t end = text.find('\n', start);
				if (end == std::string::npos) end = text.size();
				add_source(local_path(text.substr(start, end - start)));
				start = end + 1;
			}
			return 1;
		}
		default: return edelib::Window::handle(event);
		}
	}

	static std::string local_path(std::string text);

private:
	void choose(bool directory) {
		Fl_Native_File_Chooser fc;
		fc.title(directory ? _("Add a folder") : _("Add files"));
		fc.type(directory ? Fl_Native_File_Chooser::BROWSE_DIRECTORY : Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
		if (fc.show() != 0) return;
		for (int i = 0; i < fc.count(); i++) add_source(fc.filename(i));
	}

	void remove_selected() {
		for (int i = list->size(); i >= 1; i--) {
			if (!list->selected(i)) continue;
			list->remove(i);
			sources.erase(sources.begin() + (i - 1));
		}
	}

	const arc::Format *chosen() const {
		const int i = format->value();
		return i >= 0 && i < static_cast<int>(formats.size()) ? &formats[static_cast<size_t>(i)] : nullptr;
	}

	void format_changed() {
		const bool can = chosen() && chosen()->password;
		for (Fl_Widget *w : {static_cast<Fl_Widget *>(secret), static_cast<Fl_Widget *>(again)}) {
			if (can) w->activate();
			else w->deactivate();
		}
	}

	void accept() {
		if (sources.empty()) {
			edelib::message(_("Add the files or folders first."));
			return;
		}
		if (chosen() && chosen()->password && std::strcmp(secret->value(), again->value()) != 0) {
			edelib::alert(_("The two passwords are not the same."));
			return;
		}
		accepted = true;
		hide();
	}
};

// A plain path, or a local file:// URI
std::string NewDialog::local_path(std::string text) {
	while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
	if (text.rfind("file://", 0) != 0) return text;
	text.erase(0, 7);
	const size_t slash = text.find('/');
	if (slash == std::string::npos) return {};
	text.erase(0, slash);
	auto hex = [](char c) {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	std::string ret;
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0) {
			ret += static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2]));
			i += 2;
		} else {
			ret += text[i];
		}
	}
	return ret;
}

void new_archive(const std::vector<std::string> &initial) {
	if (job.running() || arc::writable_formats(tools).empty()) return;
	NewDialog dialog;
	for (const std::string &s : initial) dialog.add_source(s);
	dialog.show();
	while (dialog.shown()) Fl::wait();
	if (!dialog.accepted) return;

	const arc::Format &f = dialog.formats[static_cast<size_t>(dialog.format->value())];
	const std::string pass = f.password ? dialog.secret->value() : "";
	Fl_Native_File_Chooser fc;
	fc.title(_("Save the archive as"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
	const fs::path first(dialog.sources.front());
	const std::string parent = first.parent_path().string();
	const std::string preset = arc::stem(first.filename().string()) + f.extension;
	fc.directory(parent.c_str());
	fc.preset_file(preset.c_str());
	if (fc.show() != 0) return;
	std::string output = fc.filename();
	if (output.empty()) return;
	if (arc::stem(output) + f.extension != output) {
		output += f.extension;
		std::error_code ec;
		if (fs::exists(output, ec) && fl_choice(_("%s is there already. Replace it?"), _("Cancel"), _("Replace"),
		                                        nullptr, shown(output).c_str()) != 1)
			return;
	}

	// written aside and moved into place when it is whole
	work_folder = make_folder(fs::path(output).parent_path().string());
	if (work_folder.empty()) {
		edelib::alert(_("Can't write in the folder %s"), shown(fs::path(output).parent_path().string()).c_str());
		return;
	}
	const std::string part = work_folder + "/" + file_name(output);
	arc::Command command;
	switch (arc::create_command(tools, f.extension, part, dialog.sources, pass, command)) {
	case arc::CreateError::NONE: break;
	case arc::CreateError::SAME_NAME:
		clean_work();
		edelib::alert(_("Two of the items have the same name. Put them in separate archives."));
		return;
	default: clean_work(); edelib::alert(_("Can't create the archive.")); return;
	}
	// the archive must not be inside what it holds
	for (const std::string &s : dialog.sources) {
		std::error_code ec;
		const std::string real = fs::weakly_canonical(s, ec).string();
		if (fs::weakly_canonical(output, ec).string().rfind(real + "/", 0) == 0) {
			clean_work();
			edelib::alert(_("The archive can't be saved inside a folder that goes into it."));
			return;
		}
	}
	start(command, _("Creating..."), [part, output, pass](const arc::Result &r) {
		std::error_code ec;
		if (r.ok) fs::rename(part, output, ec);
		clean_work();
		if (!r.ok || ec) {
			status("");
			edelib::alert(_("Can't create the archive.\n%s"), first_lines(r.ok ? ec.message() : r.errors).c_str());
			return;
		}
		const arc::Tool tool = arc::prefers_sevenzip(output) && have_tool(arc::Tool::SEVENZIP) ? arc::Tool::SEVENZIP
		                       : have_tool(arc::Tool::BSDTAR)                                 ? arc::Tool::BSDTAR
		                                                                                      : arc::Tool::SEVENZIP;
		list_archive(output, tool, pass, false);
	});
}

// ---- menu ----

void new_cb(Fl_Widget *, void *) { new_archive({}); }

void open_cb(Fl_Widget *, void *) {
	if (job.running()) return;
	Fl_Native_File_Chooser fc;
	fc.title(_("Open an archive"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	const std::string filter =
		std::string(_("Archives")) + "\t*.{zip,7z,rar,tar,gz,xz,bz2,zst,tgz,txz,tbz2,iso,cab,deb,rpm,cpio,jar}\n";
	fc.filter(filter.c_str());
	if (!file_path.empty()) fc.directory(fs::path(file_path).parent_path().string().c_str());
	if (fc.show() != 0) return;
	open_archive(fc.filename());
}

void extract_all_cb(Fl_Widget *, void *) { extract(false); }
void extract_selected_cb(Fl_Widget *, void *) { extract(true); }
// the button takes the selection, if there is one
void extract_cb(Fl_Widget *, void *) {
	bool some = false;
	for (int i = 1; i <= browser->size(); i++) some = some || browser->selected(i);
	extract(some);
}
void select_all_cb(Fl_Widget *, void *) {
	for (int i = 1; i <= browser->size(); i++) browser->select(i, 1);
}
void up_cb(Fl_Widget *, void *) {
	if (folder.empty() || job.running()) return;
	const size_t slash = folder.rfind('/');
	show_folder(slash == std::string::npos ? std::string() : folder.substr(0, slash));
}
void enter_folder() {
	const int i = browser->value();
	if (i >= 1 && i <= static_cast<int>(rows.size()) && rows[static_cast<size_t>(i - 1)].folder)
		show_folder(std::string(rows[static_cast<size_t>(i - 1)].path));
}
void browser_cb(Fl_Widget *, void *) {
	if (Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE) {
		Fl::event_clicks(0);
		enter_folder();
	}
}
void quit_cb(Fl_Widget *, void *) { win->hide(); }

Fl_Menu_Item items[] = {
	{N_("&Archive"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&New..."), FL_CTRL + 'n', new_cb},
	{N_("&Open..."), FL_CTRL + 'o', open_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Extract all..."), FL_CTRL + 'e', extract_all_cb},
	{N_("Extract &selected..."), FL_CTRL + FL_SHIFT + 'e', extract_selected_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Quit"), FL_CTRL + 'q', quit_cb},
	{nullptr},
	{N_("&Edit"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("Select &all"), FL_CTRL + 'a', select_all_cb},
	{nullptr},
	{nullptr}
};

class MainWindow : public edelib::Window {
public:
	using edelib::Window::Window;
	int handle(int event) override {
		switch (event) {
		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
		case FL_DND_RELEASE: return 1;
		case FL_PASTE: {
			std::string text(Fl::event_text(), Fl::event_length());
			const size_t line = text.find('\n');
			if (line != std::string::npos) text.erase(line);
			const std::string path = NewDialog::local_path(text);
			if (!path.empty()) open_archive(path);
			return 1;
		}
		case FL_KEYBOARD:
		case FL_SHORTCUT:
			if (Fl::event_key() == FL_Escape) return 1;  // Escape does not close the window
			if (Fl::event_key() == FL_BackSpace) {
				up_cb(nullptr, nullptr);
				return 1;
			}
			if (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				enter_folder();
				return 1;
			}
			break;
		default: break;
		}
		return edelib::Window::handle(event);
	}
};

Fl_Button *tool(int &x, int w, const char *label, const char *tip, Fl_Callback *callback) {
	auto *b = new Fl_Button(x, MENU_H + 3, w, BAR_H - 6, label);
	b->tooltip(tip);
	b->callback(callback);
	x += w + 2;
	return b;
}

void make_window() {
	win = new MainWindow(WIDTH, HEIGHT);
	win->copy_label(_("Archive Manager"));

	menu = new Fl_Menu_Bar(0, 0, WIDTH, MENU_H);
	ede_translate_menu(items);
	menu->menu(items);

	auto *toolbar = new Fl_Group(0, MENU_H, WIDTH, BAR_H);
	int x = 4;
	new_button = tool(x, 70, _("New"), _("Create an archive"), new_cb);
	open_button = tool(x, 70, _("Open"), _("Open an archive"), open_cb);
	extract_button = tool(x, 90, _("Extract"), _("Extract what is selected, or everything"), extract_cb);
	x += 10;
	up_button = tool(x, 60, _("Up"), _("Go to the folder above"), up_cb);
	folder_box = new Fl_Box(x + 4, MENU_H + 3, std::max(1, WIDTH - x - 8), BAR_H - 6);
	folder_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	toolbar->resizable(folder_box);
	toolbar->end();

	static const int columns[] = {380, 90, 0};
	browser = new Fl_Multi_Browser(0, MENU_H + BAR_H, WIDTH, HEIGHT - MENU_H - BAR_H - STATUS_H);
	browser->column_widths(columns);
	browser->column_char('\t');
	browser->format_char(0);
	browser->when(FL_WHEN_RELEASE_ALWAYS);
	browser->callback(browser_cb);

	auto *bottom = new Fl_Group(0, HEIGHT - STATUS_H, WIDTH, STATUS_H);
	status_box = new Fl_Box(6, HEIGHT - STATUS_H + 2, WIDTH - 110, STATUS_H - 4);
	status_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	cancel_button = new Fl_Button(WIDTH - 96, HEIGHT - STATUS_H + 3, 90, STATUS_H - 6, _("Cancel"));
	cancel_button->callback(cancel_cb);
	bottom->resizable(status_box);
	bottom->end();

	win->end();
	win->resizable(browser);
	win->size_range(440, 260);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-archive");

	bool add = false;
	std::vector<std::string> paths;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--help") == 0) {
			std::printf("%s", _("Usage: ede-archive [ARCHIVE]\n       ede-archive --add FILE...\n\n"
			                    "Shows, extracts and creates archives.\n"));
			return 0;
		}
		if (std::strcmp(argv[i], "--add") == 0 && !add && paths.empty()) add = true;
		else paths.push_back(NewDialog::local_path(argv[i]));
	}

	tools = arc::find_tools(std::getenv("PATH"));
	make_window();
	update();
	win->show();
	browser->take_focus();
	if (add) new_archive(paths);
	else if (!paths.empty()) open_archive(paths.front());
	else status(_("Open an archive with Ctrl+O, or create one with Ctrl+N."));
	const int ret = Fl::run();
	job.cancel();
	clean_work();
	return ret;
}
