// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-scan: scans pages and saves them as PDF, PNG or JPEG. A front end of scanimage (SANE).

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/IconLoader.h>
#include <edelib/ImageOps.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <config.h>

#include "save.h"
#include "scan.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Progress.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr double POLL_TIME = 0.1;
// scanimage is given this long to stop the scanner before it is killed
constexpr double CANCEL_TIME = 10.0;

struct Page {
	std::string file;
	int turns = 0;  // quarter turns clockwise, applied when shown and saved
	int dpi = 0;
};

struct Paper {
	const char *name;
	double width, height;  // millimetres
};

const Paper PAPERS[] = {{N_("A4"), 210, 297},
                        {N_("Letter"), 215.9, 279.4},
                        {N_("A5"), 148, 210},
                        {N_("Photo 10 x 15 cm"), 100, 150}};

enum class Job { NONE, LIST, OPTIONS, SCAN };

Fl_Double_Window *win;
Fl_Choice *device_choice, *source_choice, *mode_choice, *resolution_choice, *size_choice;
Fl_Button *refresh_button, *scan_button, *previous_button, *next_button, *left_button, *right_button,
    *remove_button, *save_button;
Fl_Progress *progress;
Fl_Box *status_line, *page_label;

edelib::Child child;
Job job = Job::NONE;
bool cancelled = false, unsaved = false, have_scanimage = false;

std::vector<scan::Device> devices;
scan::Options options;
bool options_known = false;
std::vector<int> offered_resolutions;
std::vector<Paper> offered_sizes;

std::vector<Page> pages;
std::size_t shown = 0;

std::string work_dir;
unsigned scans = 0;
// the scan that is running
std::string scan_target;
bool scan_feeder = false;
int scan_dpi = 0;

// '@' starts a symbol in FLTK labels
std::string label_safe(const std::string &text) {
	std::string out;
	for (char ch : text) {
		if (ch == '@') out += '@';
		out += ch;
	}
	return out;
}

void say(const std::string &text) {
	status_line->copy_label(label_safe(text).c_str());
	win->redraw();
}

// Adds an entry whose text is shown as it is ('/', '&' and '_' mean something in a menu)
void add_entry(Fl_Choice *choice, const std::string &text) {
	std::string shown_text;
	for (char ch : text) {
		if (ch == '&') shown_text += '&';
		shown_text += ch;
	}
	const int i = choice->add("?", 0, nullptr, nullptr, 0);
	// add() returns the same entry for a repeated label: this one is renamed at once
	choice->replace(i, shown_text.c_str());
}

// The words scanimage uses, translated where they are the usual ones
std::string word_shown(const std::string &word) {
	static const char *const KNOWN[] = {N_("Color"),   N_("Gray"), N_("Lineart"), N_("Halftone"), N_("Flatbed"),
	                                    N_("Automatic Document Feeder"), N_("ADF"), N_("ADF Duplex")};
	for (const char *known : KNOWN)
		if (word == known) return _(known);
	return word;
}

// -- the pages ---------------------------------------------------------------------------

// The picture of a page, turned as the user left it; nullptr if it cannot be read
std::unique_ptr<Fl_RGB_Image> page_picture(const Page &page) {
	auto png = std::make_unique<Fl_PNG_Image>(page.file.c_str());
	if (png->fail() || !png->array) return nullptr;
	std::unique_ptr<Fl_RGB_Image> turned;
	switch (page.turns) {
		case 1: turned.reset(edelib::image_rotate90(png.get(), true)); break;
		case 2: turned.reset(edelib::image_rotate180(png.get())); break;
		case 3: turned.reset(edelib::image_rotate90(png.get(), false)); break;
		default: return png;
	}
	return turned;
}

class Preview : public Fl_Widget {
public:
	Preview(int x, int y, int w, int h) : Fl_Widget(x, y, w, h, nullptr) {}

	void show_page(const Page *page) {
		picture_ = page ? page_picture(*page) : nullptr;
		failed_ = page && !picture_;
		redraw();
	}

	void draw() override {
		fl_draw_box(FL_DOWN_BOX, x(), y(), w(), h(), FL_BACKGROUND2_COLOR);
		if (!picture_) {
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			fl_draw(failed_ ? _("This page can't be shown.") : _("What you scan is shown here."), x() + 12,
			        y() + 12, w() - 24, h() - 24, Fl_Align(FL_ALIGN_CENTER | FL_ALIGN_WRAP), nullptr, 0);
			return;
		}
		// drawn smaller, never larger; the pixels are kept, so a scaled screen is sharp
		picture_->scale(std::max(1, w() - 8), std::max(1, h() - 8), 1, 0);
		picture_->draw(x() + (w() - picture_->w()) / 2, y() + (h() - picture_->h()) / 2);
	}

private:
	std::unique_ptr<Fl_RGB_Image> picture_;
	bool failed_ = false;
};

Preview *preview;

void update_controls();

void show_current() {
	if (shown >= pages.size()) shown = pages.empty() ? 0 : pages.size() - 1;
	preview->show_page(pages.empty() ? nullptr : &pages[shown]);
	char text[64] = "";
	if (!pages.empty()) std::snprintf(text, sizeof(text), _("Page %zu of %zu"), shown + 1, pages.size());
	page_label->copy_label(text);
	update_controls();
}

void enable(Fl_Widget *w, bool on) {
	if (on) w->activate();
	else w->deactivate();
}

void update_controls() {
	const bool idle = job == Job::NONE;
	const bool scanning = job == Job::SCAN;
	enable(device_choice, idle && !devices.empty());
	enable(refresh_button, idle && have_scanimage);
	enable(source_choice, idle && options_known && source_choice->size() > 1);
	enable(mode_choice, idle && options_known && mode_choice->size() > 1);
	enable(resolution_choice, idle && options_known && !offered_resolutions.empty());
	enable(size_choice, idle && options_known && !offered_sizes.empty());
	enable(scan_button, scanning ? !cancelled : idle && options_known);
	scan_button->label(scanning ? _("&Cancel") : _("&Scan"));
	enable(previous_button, shown > 0);
	enable(next_button, shown + 1 < pages.size());
	for (Fl_Widget *w : {static_cast<Fl_Widget *>(left_button), static_cast<Fl_Widget *>(right_button)})
		enable(w, !pages.empty());
	enable(remove_button, !pages.empty());
	enable(save_button, !pages.empty() && !scanning);
	if (scanning) progress->show();
	else progress->hide();
	win->redraw();
}

// -- the scanner -------------------------------------------------------------------------

void job_poll(void *);

bool start_job(Job wanted, const std::vector<std::string> &argv) {
	job = wanted;
	cancelled = false;
	if (!child.start(argv)) {
		job = Job::NONE;
		say(_("Can't run scanimage."));
		update_controls();
		return false;
	}
	Fl::add_timeout(POLL_TIME, job_poll);
	update_controls();
	return true;
}

std::string chosen_word(const Fl_Choice *choice, const scan::Choices &c) {
	const int i = choice->value();
	if (i < 0 || i >= int(c.words.size())) return {};
	return c.words[i];
}

void fill_words(Fl_Choice *choice, const scan::Choices &c, const std::string &wanted) {
	choice->clear();
	for (const std::string &word : c.words) add_entry(choice, word_shown(word));
	for (const std::string &name : {wanted, c.current})
		for (std::size_t i = 0; i < c.words.size(); i++)
			if (c.words[i] == name) {
				choice->value(int(i));
				return;
			}
	if (!c.words.empty()) choice->value(0);
}

void fill_options(const std::string &wanted_source) {
	const std::string wanted_mode = chosen_word(mode_choice, options.mode);
	options = scan::parse_options(child.output());

	fill_words(source_choice, options.source, wanted_source);
	// colour is what is expected, when nothing was chosen
	fill_words(mode_choice, options.mode, wanted_mode.empty() ? "Color" : wanted_mode);

	offered_resolutions = scan::resolutions(options.resolution);
	const int preferred = scan::preferred_resolution(offered_resolutions, options.resolution);
	resolution_choice->clear();
	for (std::size_t i = 0; i < offered_resolutions.size(); i++) {
		char text[32];
		std::snprintf(text, sizeof(text), _("%d dpi"), offered_resolutions[i]);
		add_entry(resolution_choice, text);
		if (offered_resolutions[i] == preferred) resolution_choice->value(int(i));
	}

	offered_sizes.clear();
	size_choice->clear();
	if (options.width.range && options.height.range) {
		offered_sizes.push_back({N_("The whole glass"), options.width.max, options.height.max});
		// a millimetre of slack: scanners say 215.9 or 215.88 for the same paper
		for (const Paper &p : PAPERS)
			if (p.width <= options.width.max + 1 && p.height <= options.height.max + 1) offered_sizes.push_back(p);
		for (const Paper &p : offered_sizes) add_entry(size_choice, _(p.name));
		// A4 where the glass takes it, else the whole glass
		size_choice->value(offered_sizes.size() > 1 && std::strcmp(offered_sizes[1].name, "A4") == 0 ? 1 : 0);
	}
}

void query_options(const std::string &source) {
	const int i = device_choice->value();
	if (i < 0 || i >= int(devices.size())) return;
	options_known = false;
	say(_("Asking the scanner what it can do..."));
	start_job(Job::OPTIONS, scan::options_command(devices[i].name, source));
}

void list_scanners() {
	devices.clear();
	options_known = false;
	options = {};
	device_choice->clear();
	for (Fl_Choice *c : {source_choice, mode_choice, resolution_choice, size_choice}) c->clear();
	say(_("Looking for scanners..."));
	start_job(Job::LIST, {"scanimage", "-f", scan::DEVICE_FORMAT});
}

void add_page(const std::string &file) {
	std::error_code error;
	if (fs::file_size(file, error) == 0 || error) return;
	pages.push_back({file, 0, scan_dpi});
	unsaved = true;
}

void cancel_timeout(void *) {
	if (job == Job::SCAN) child.stop();  // job_poll sees it has ended
}

void scan_finished() {
	Fl::remove_timeout(cancel_timeout);
	const std::size_t before = pages.size();
	const bool ok = child.succeeded();
	if (scan_feeder) {
		// the sheets already read are kept, whatever happened next
		for (unsigned n = 1;; n++) {
			std::string file = scan_target;
			file.replace(file.rfind("%d"), 2, std::to_string(n));
			if (!fs::exists(file)) break;
			add_page(file);
		}
	} else if (ok && !cancelled)
		add_page(scan_target);

	if (pages.size() > before) shown = before;
	if (cancelled)
		say(_("Scanning cancelled."));
	else if (!ok || pages.size() == before)
		say(std::string(_("The scan failed.")) + " " + scan::last_error(child.errors()));
	else
		say("");
	show_current();
}

void job_poll(void *) {
	const bool ended = child.poll();
	if (job == Job::SCAN && !ended) {
		const double done = scan::parse_progress(child.errors());
		if (done >= 0) progress->value(float(done));
	}
	if (!ended) {
		Fl::repeat_timeout(POLL_TIME, job_poll);
		return;
	}
	const Job finished = job;
	job = Job::NONE;
	if (finished == Job::LIST) {
		devices = scan::parse_devices(child.output());
		for (const scan::Device &d : devices) add_entry(device_choice, d.label);
		if (devices.empty()) {
			const std::string why = child.succeeded() ? "" : scan::last_error(child.errors());
			say(std::string(_("No scanner found. Connect it, turn it on and press \"Search again\".")) +
			    (why.empty() ? "" : " " + why));
		} else {
			device_choice->value(0);
			query_options("");
		}
	} else if (finished == Job::OPTIONS) {
		if (child.succeeded()) {
			const std::string source = chosen_word(source_choice, options.source);
			fill_options(source);
			options_known = true;
			say("");
		} else
			say(std::string(_("The scanner does not answer.")) + " " + scan::last_error(child.errors()));
	} else if (finished == Job::SCAN) {
		scan_finished();
		return;
	}
	update_controls();
}

bool make_work_dir() {
	if (!work_dir.empty()) return true;
	const char *cache = std::getenv("XDG_CACHE_HOME");
	const char *home = std::getenv("HOME");
	// not in XDG_RUNTIME_DIR: that is memory, and pages are large
	std::string base = cache && *cache ? cache : std::string(home ? home : "/tmp") + "/.cache";
	base += "/ede-scan";
	std::error_code error;
	fs::create_directories(base, error);
	std::string name = base + "/pages-XXXXXX";
	if (error || !mkdtemp(name.data())) return false;
	work_dir = name;
	return true;
}

void start_scan() {
	const int d = device_choice->value();
	if (d < 0 || d >= int(devices.size()) || !options_known) return;
	if (!make_work_dir()) {
		say(_("Can't create a temporary folder."));
		return;
	}
	scan::Settings settings;
	settings.source = chosen_word(source_choice, options.source);
	settings.mode = chosen_word(mode_choice, options.mode);
	const int r = resolution_choice->value();
	if (r >= 0 && r < int(offered_resolutions.size())) settings.resolution = offered_resolutions[r];
	const int s = size_choice->value();
	if (s >= 0 && s < int(offered_sizes.size())) {
		settings.width = offered_sizes[s].width;
		settings.height = offered_sizes[s].height;
	}
	scan_dpi = settings.resolution;
	scan_feeder = options.source.present && scan::is_feeder(settings.source);
	scan_target = work_dir + "/" + std::to_string(++scans) + (scan_feeder ? "-%d.png" : ".png");
	progress->value(0);
	say(_("Scanning..."));
	start_job(Job::SCAN, scan::scan_command(devices[d].name, settings, options, scan_target));
}

// -- saving ------------------------------------------------------------------------------

scan::Image page_image(std::size_t i) {
	scan::Image image;
	const auto picture = page_picture(pages[i]);
	if (!picture) return image;
	image.width = picture->data_w();
	image.height = picture->data_h();
	image.depth = picture->d();
	image.dpi = pages[i].dpi;
	const std::size_t line = static_cast<std::size_t>(image.width) * image.depth;
	const std::size_t step = picture->ld() ? picture->ld() : line;
	image.pixels.reserve(line * image.height);
	for (int y = 0; y < image.height; y++)
		image.pixels.insert(image.pixels.end(), picture->array + y * step, picture->array + y * step + line);
	return image;
}

bool may_replace(const std::string &path) {
	edelib::MessageBox box;
	const std::string text = std::string(_("This file exists already:")) + "\n" + path;
	box.set_text(text.c_str());
	box.set_theme_icon(MSGBOX_ICON_WARNING);
	box.add_button(_("&Cancel"), edelib::MSGBOX_BUTTON_RETURN);
	box.add_button(_("&Replace"));
	return box.run() == 1;
}

bool save_pages(const std::string &path, scan::Format format) {
	if (format == scan::Format::PDF) return scan::save_pdf(path, pages.size(), page_image);
	const auto one = format == scan::Format::PNG ? scan::save_png : scan::save_jpeg;
	if (pages.size() == 1) return one(path, page_image(0));
	for (std::size_t i = 0; i < pages.size(); i++)
		if (!one(scan::numbered(path, i + 1), page_image(i))) return false;
	return true;
}

void save_cb(Fl_Widget *, void *) {
	if (pages.empty() || job == Job::SCAN) return;
	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	chooser.title(_("Save the scanned pages"));
	const std::string filter = std::string(_("PDF document, all pages")) + "\t*.pdf\n" +
	                           _("PNG images, one per page") + "\t*.png\n" + _("JPEG images, one per page") +
	                           "\t*.jpg";
	chooser.filter(filter.c_str());
	chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
	chooser.preset_file(_("scan.pdf"));
	if (chooser.show() != 0 || !chooser.filename() || !*chooser.filename()) return;

	std::string path = chooser.filename();
	scan::Format format = scan::format_of(path);
	if (format == scan::Format::UNKNOWN) {
		// no ending: the kind chosen in the dialog gives it
		const int kind = chooser.filter_value();
		format = kind == 1 ? scan::Format::PNG : kind == 2 ? scan::Format::JPEG : scan::Format::PDF;
		path += kind == 1 ? ".png" : kind == 2 ? ".jpg" : ".pdf";
		if (fs::exists(path) && !may_replace(path)) return;
	}
	// the dialog only asked about the name typed, not about the numbered ones
	if (format != scan::Format::PDF && pages.size() > 1)
		for (std::size_t i = 0; i < pages.size(); i++)
			if (const std::string file = scan::numbered(path, i + 1); fs::exists(file)) {
				if (!may_replace(file)) return;
				break;
			}

	say(_("Saving..."));
	win->cursor(FL_CURSOR_WAIT);
	Fl::flush();
	const bool ok = save_pages(path, format);
	win->cursor(FL_CURSOR_DEFAULT);
	if (ok) {
		unsaved = false;
		say(std::string(_("Saved: ")) + path);
	} else
		say(std::string(_("Can't save: ")) + path);
}

// -- the window --------------------------------------------------------------------------

void scan_cb(Fl_Widget *, void *) {
	if (job == Job::SCAN) {
		if (cancelled) return;
		cancelled = true;
		child.interrupt();  // lets scanimage stop the scanner
		Fl::add_timeout(CANCEL_TIME, cancel_timeout);
		say(_("Cancelling..."));
		update_controls();
	} else if (job == Job::NONE)
		start_scan();
}

void device_cb(Fl_Widget *, void *) {
	options = {};
	for (Fl_Choice *c : {source_choice, mode_choice, resolution_choice, size_choice}) c->clear();
	query_options("");
}

void source_cb(Fl_Widget *, void *) { query_options(chosen_word(source_choice, options.source)); }

void refresh_cb(Fl_Widget *, void *) { list_scanners(); }

void previous_cb(Fl_Widget *, void *) {
	if (shown > 0) shown--;
	show_current();
}

void next_cb(Fl_Widget *, void *) {
	if (shown + 1 < pages.size()) shown++;
	show_current();
}

void turn(int quarters) {
	if (pages.empty()) return;
	pages[shown].turns = (pages[shown].turns + quarters) % 4;
	unsaved = true;
	show_current();
}

void left_cb(Fl_Widget *, void *) { turn(3); }
void right_cb(Fl_Widget *, void *) { turn(1); }

void remove_cb(Fl_Widget *, void *) {
	if (pages.empty()) return;
	unlink(pages[shown].file.c_str());
	pages.erase(pages.begin() + shown);
	if (pages.empty()) unsaved = false;
	show_current();
}

void close_cb(Fl_Widget *, void *) {
	if (unsaved) {
		edelib::MessageBox box;
		box.set_text(_("There are pages not saved. Close and lose them?"));
		box.set_theme_icon(MSGBOX_ICON_WARNING);
		box.add_button(_("&Cancel"), edelib::MSGBOX_BUTTON_RETURN);
		box.add_button(_("Close &without saving"));
		if (box.run() != 1) return;
	}
	win->hide();
}

Fl_Choice *make_choice(int y, const char *text) {
	auto *c = new Fl_Choice(10, y, 230, 26, text);
	c->align(FL_ALIGN_TOP_LEFT);
	return c;
}

void make_window() {
	constexpr int W = 760, H = 540;
	win = new edelib::Window(W, H, _("Scanner"));

	auto *side = new Fl_Group(0, 0, 250, H);
	device_choice = make_choice(28, _("Scanner"));
	device_choice->callback(device_cb);
	refresh_button = new Fl_Button(10, 60, 230, 26, _("Search &again"));
	edelib::button_icon(refresh_button, "view-refresh");
	refresh_button->callback(refresh_cb);
	source_choice = make_choice(112, _("Source"));
	source_choice->callback(source_cb);
	mode_choice = make_choice(164, _("Colour"));
	resolution_choice = make_choice(216, _("Resolution"));
	size_choice = make_choice(268, _("Paper size"));
	scan_button = new Fl_Button(10, 314, 230, 34, _("&Scan"));
	edelib::button_icon(scan_button, "scanner");
	scan_button->shortcut(FL_CTRL + FL_Enter);
	scan_button->callback(scan_cb);
	progress = new Fl_Progress(10, 354, 230, 16);
	progress->minimum(0);
	progress->maximum(100);
	progress->selection_color(FL_SELECTION_COLOR);
	status_line = new Fl_Box(10, 378, 230, H - 378 - 10);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	side->end();
	side->resizable(status_line);

	auto *right = new Fl_Group(250, 0, W - 250, H);
	preview = new Preview(250, 10, W - 260, H - 90);
	auto *pager = new Fl_Group(250, H - 74, W - 260, 28);
	previous_button = new Fl_Button(250, H - 74, 32, 28, "@<");
	previous_button->tooltip(_("Previous page"));
	previous_button->shortcut(FL_Page_Up);
	previous_button->callback(previous_cb);
	page_label = new Fl_Box(286, H - 74, 110, 28);
	next_button = new Fl_Button(400, H - 74, 32, 28, "@>");
	next_button->tooltip(_("Next page"));
	next_button->shortcut(FL_Page_Down);
	next_button->callback(next_cb);
	auto *space = new Fl_Box(432, H - 74, 8, 28);
	left_button = new Fl_Button(440, H - 74, 100, 28, _("Turn &left"));
	edelib::button_icon(left_button, "object-rotate-left");
	left_button->callback(left_cb);
	right_button = new Fl_Button(544, H - 74, 100, 28, _("Turn &right"));
	edelib::button_icon(right_button, "object-rotate-right");
	right_button->callback(right_cb);
	remove_button = new Fl_Button(648, H - 74, W - 658, 28, _("&Delete"));
	edelib::button_icon(remove_button, "edit-delete");
	remove_button->shortcut(FL_Delete);
	remove_button->callback(remove_cb);
	pager->end();
	pager->resizable(space);
	auto *bottom = new Fl_Group(250, H - 38, W - 260, 28);
	auto *gap = new Fl_Box(250, H - 38, W - 250 - 232, 28);
	save_button = new Fl_Button(W - 222, H - 38, 116, 28, _("Sa&ve..."));
	edelib::button_icon(save_button, "document-save-as");
	save_button->shortcut(FL_CTRL + 's');
	save_button->callback(save_cb);
	auto *close_button = new Fl_Button(W - 98, H - 38, 88, 28, _("Close"));
	close_button->callback(close_cb);
	bottom->end();
	bottom->resizable(gap);
	right->end();
	right->resizable(preview);

	win->end();
	win->resizable(right);
	win->size_range(W, H);
	win->callback(close_cb);
}

void usage() {
	std::printf("%s", _("Usage: ede-scan\n\n"
	                    "Scans pages and saves them as PDF, PNG or JPEG. It uses scanimage (SANE).\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-scan");

	for (int i = 1; i < argc; i++) {
		usage();
		return std::strcmp(argv[i], "--help") == 0 ? 0 : 1;
	}

	fl_open_display();
	edelib::IconLoader::init();  // the icons of the dialogs
	make_window();
	win->show();
	have_scanimage = edelib::have_program("scanimage");
	if (have_scanimage) list_scanners();
	else {
		say(_("Scanning needs the program scanimage (package sane-utils), which is not installed."));
		update_controls();
	}
	show_current();

	Fl::run();

	// closed while scanning: scanimage is given a moment to stop the scanner
	if (job == Job::SCAN) {
		child.interrupt();
		for (int i = 0; i < 30 && !child.poll(); i++) usleep(100000);
	}
	child.stop();
	if (!work_dir.empty()) {
		std::error_code error;
		fs::remove_all(work_dir, error);
	}
	delete win;
	edelib::IconLoader::shutdown();
	return 0;
}
