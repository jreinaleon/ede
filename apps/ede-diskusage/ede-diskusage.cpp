// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-diskusage: what takes the space of a folder or of the whole disk, as a list sorted by
// size and as rings (the folder in the middle, each ring one level further inside).
// Nothing is changed on the disk: a folder is opened in the file manager.

#include <edelib/ToolBar.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>
#include <edelib/SizeFormat.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "scan.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Table_Row.H>
#include <FL/Fl_Tile.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>
#include <sys/statvfs.h>
#include <thread>
#include <vector>

namespace {

using diskusage::Kind;
using diskusage::Node;

constexpr int WIN_W = 760, WIN_H = 500, GAP = 8, LINE = 24, BUTTON_H = 28, LIST_W = 420;
constexpr int RINGS = 4;

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[512];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

void set_label(Fl_Widget *w, const std::string &text) {
	const std::string shown = literal(text);
	if (w->label() && shown == w->label()) return;
	w->copy_label(shown.c_str());
	if (w->parent()) w->parent()->redraw();
}

std::string size_text(std::uint64_t bytes) { return edelib::format_size(double(bytes)); }

std::string name_of(const Node &node) {
	if (node.kind == Kind::SmallFiles)
		return format(_("%llu smaller files"), static_cast<unsigned long long>(node.files));
	return diskusage::printable(node.name);
}

double share(const Node &part, const Node &whole) {
	return whole.size ? double(part.size) / double(whole.size) : 0;
}

// ------------------------------------------------------------------ state

struct Volume {
	std::uint64_t total = 0, free = 0;
};

// one scan and what its thread fills in; read by the window only when `done`
struct Job {
	std::string path;
	std::string show;  // folder to go back to after scanning again
	diskusage::Progress progress;
	diskusage::Result result;
	Volume volume;
	std::atomic<bool> done{false};
};

edelib::Window *win;
Fl_Button *up_button, *again_button;
Fl_Box *path_line, *status_line;
Fl_Menu_Button *context_menu;

std::shared_ptr<Job> job;  // the scan under way
std::unique_ptr<Node> tree;
Node *in_view = nullptr;  // the folder shown, inside `tree`
Volume volume;
std::uint64_t unreadable = 0;

void show_folder(Node *folder, const Node *choose = nullptr);
void start_scan(const std::string &path, const std::string &show = {});
void activate_node(Node *node);
void go_up();
void selection_changed();

// ------------------------------------------------------------------ list

class List : public Fl_Table_Row {
public:
	enum { NAME, SIZE, SHARE, FILES, COLUMNS };

	List(int X, int Y, int W, int H) : Fl_Table_Row(X, Y, W, H) {
		cols(COLUMNS);
		col_header(1);
		col_header_height(LINE);
		col_resize(1);
		type(SELECT_SINGLE);
		when(FL_WHEN_CHANGED | FL_WHEN_RELEASE);
		end();
		fit();
	}

	void count(int n) {
		rows(n);
		row_height_all(LINE - 2);
		redraw();
	}

	int selected() {
		for (int r = 0; r < rows(); r++)
			if (row_selected(r)) return r;
		return -1;
	}

	Node *node(int row) const {
		if (!in_view || row < 0 || row >= static_cast<int>(in_view->children.size())) return nullptr;
		return in_view->children[std::size_t(row)].get();
	}

	void choose(int row) {
		select_all_rows(0);
		select_row(row, 1);
		const int visible = std::max(1, (h() - col_header_height()) / (LINE - 2));
		if (row < row_position()) row_position(row);
		else if (row >= row_position() + visible) row_position(row - visible + 1);
		redraw();
		selection_changed();
	}

	void resize(int X, int Y, int W, int H) override {
		Fl_Table_Row::resize(X, Y, W, H);
		fit();
	}

	int handle(int event) override {
		if (event == FL_FOCUS || event == FL_UNFOCUS) return 1;
		if (event == FL_KEYBOARD && Fl::focus() == this) {
			const int page = std::max(1, h() / (LINE - 2) - 2);
			int row = selected();
			switch (Fl::event_key()) {
				case FL_Up: row = row < 0 ? 0 : row - 1; break;
				case FL_Down: row = row + 1; break;
				case FL_Page_Up: row = row - page; break;
				case FL_Page_Down: row = row + page; break;
				case FL_Home: row = 0; break;
				case FL_End: row = rows() - 1; break;
				case FL_Right:
				case FL_Enter:
				case FL_KP_Enter:
					activate_node(node(row));
					return 1;
				case FL_Left:
				case FL_BackSpace:
					go_up();
					return 1;
				case FL_Menu:
					popup();
					return 1;
				case FL_F + 10:
					if (!Fl::event_state(FL_SHIFT)) return 0;
					popup();
					return 1;
				default: return 0;
			}
			if (rows() > 0) choose(std::clamp(row, 0, rows() - 1));
			return 1;
		}
		if (event == FL_PUSH) {
			take_focus();
			const int button = Fl::event_button();
			const bool twice = Fl::event_clicks() > 0;
			const int used = Fl_Table_Row::handle(event);
			int R, C;
			ResizeFlag flag;
			if (cursor2rowcol(R, C, flag) == CONTEXT_CELL) {
				choose(R);
				if (button == FL_RIGHT_MOUSE) popup();
				else if (button == FL_LEFT_MOUSE && twice) {
					Fl::event_clicks(0);
					activate_node(node(R));
				}
				return 1;
			}
			return used;
		}
		const int used = Fl_Table_Row::handle(event);
		if (event == FL_RELEASE) selection_changed();
		return used;
	}

	void popup() {
		if (node(selected())) context_menu->popup();
	}

protected:
	void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override {
		static const char *const TITLE[] = {N_("Name"), N_("Size"), N_("Share"), N_("Files")};
		const Fl_Align align = C == NAME ? FL_ALIGN_LEFT : FL_ALIGN_RIGHT;
		if (context == CONTEXT_COL_HEADER) {
			fl_push_clip(X, Y, W, H);
			fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, FL_BACKGROUND_COLOR);
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
			fl_draw(_(TITLE[C]), X + 4, Y, W - 8, H, align);
			fl_pop_clip();
			return;
		}
		const Node *n = node(R);
		if (context != CONTEXT_CELL || !n) return;
		const bool chosen = row_selected(R);
		const Fl_Color back = chosen ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
		const Fl_Color fore = chosen ? fl_contrast(FL_FOREGROUND_COLOR, back) : FL_FOREGROUND_COLOR;
		fl_push_clip(X, Y, W, H);
		fl_color(back);
		fl_rectf(X, Y, W, H);
		fl_font(n->kind == Kind::Folder ? FL_HELVETICA_BOLD : FL_HELVETICA, FL_NORMAL_SIZE);
		std::string text;
		switch (C) {
			case NAME:
				text = name_of(*n);
				if (n->kind == Kind::Folder || n->kind == Kind::Mount) text += '/';
				if (n->kind == Kind::Mount) text += std::string(" — ") + _("another disk");
				if (n->unreadable) text += std::string(" — ") + _("cannot be read");
				break;
			case SIZE: text = n->kind == Kind::Mount ? "" : size_text(n->size); break;
			case SHARE: {
				const double part = share(*n, *in_view);
				fl_color(fl_color_average(fl_rgb_color(40, 110, 200), back, 0.45f));
				fl_rectf(X + 2, Y + 3, static_cast<int>((W - 4) * part + 0.5), H - 6);
				if (n->kind != Kind::Mount) text = format("%.1f %%", part * 100);
				break;
			}
			case FILES:
				if (n->kind == Kind::Folder) text = std::to_string(n->files);
				break;
		}
		fl_color(fore);
		// no symbols: names are drawn as they are
		fl_draw(text.c_str(), X + 4, Y, W - 8, H, align, nullptr, 0);
		fl_pop_clip();
	}

private:
	void fit() {
		col_width(SIZE, 80);
		col_width(SHARE, 86);
		col_width(FILES, 60);
		col_width(NAME, std::max(120, w() - 226 - Fl::scrollbar_size() - 4));
	}
};

List *list;

// ------------------------------------------------------------------ rings

// The folder shown in the middle and what it holds around it: the angle of each piece is its
// share of the space. A click enters a folder; a click in the middle goes up.
class Rings : public Fl_Widget {
public:
	Rings(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	void reset() {
		pointed_ = nullptr;
		redraw();
	}

	void draw() override {
		draw_box(FL_FLAT_BOX, color());
		pieces_.clear();
		if (!in_view) return;
		add(*in_view, 0, 360, 1);
		const int cx = x() + w() / 2, cy = y() + h() / 2;
		const int outer = std::max(20, std::min(w(), h()) / 2 - 4);
		inner_ = outer / 3.0;
		step_ = (outer - inner_) / RINGS;
		const Node *chosen = list->node(list->selected());
		fl_push_clip(x(), y(), w(), h());
		// the outer ring first: each one inside covers the middle of the one outside
		for (int depth = RINGS; depth >= 1; depth--) {
			const int r = static_cast<int>(inner_ + step_ * depth + 0.5);
			for (const Piece &p : pieces_) {
				if (p.depth != depth) continue;
				fl_color(color_of(p, chosen));
				fl_pie(cx - r, cy - r, 2 * r, 2 * r, p.from, p.to);
			}
			fl_color(color());
			const double low = inner_ + step_ * (depth - 1);
			for (const Piece &p : pieces_) {
				if (p.depth != depth) continue;
				for (double angle : {p.from, p.to}) {
					const double a = angle * std::numbers::pi / 180;
					fl_line(cx + static_cast<int>(std::lround(low * std::cos(a))),
					        cy - static_cast<int>(std::lround(low * std::sin(a))),
					        cx + static_cast<int>(std::lround(r * std::cos(a))),
					        cy - static_cast<int>(std::lround(r * std::sin(a))));
				}
			}
			fl_arc(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
		}
		const int r = static_cast<int>(inner_);
		fl_color(FL_BACKGROUND2_COLOR);
		fl_pie(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
		fl_color(FL_FOREGROUND_COLOR);
		fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
		fl_draw(size_text(in_view->size).c_str(), cx - r, cy - r, 2 * r, 2 * r, FL_ALIGN_CENTER, nullptr, 0);
		fl_pop_clip();
	}

	int handle(int event) override {
		switch (event) {
			case FL_ENTER: return 1;
			case FL_MOVE:
			case FL_LEAVE: {
				const Node *n = event == FL_MOVE ? at(Fl::event_x(), Fl::event_y()) : nullptr;
				if (n != pointed_) {
					pointed_ = n;
					show_pointed(n);
				}
				return 1;
			}
			case FL_PUSH: {
				if (!in_view || Fl::event_button() != FL_LEFT_MOUSE) return 1;
				const double dx = Fl::event_x() - (x() + w() / 2), dy = Fl::event_y() - (y() + h() / 2);
				if (std::hypot(dx, dy) < inner_) {
					go_up();
					return 1;
				}
				if (Node *n = at(Fl::event_x(), Fl::event_y())) {
					if (n->kind == Kind::Folder || n->kind == Kind::Mount) activate_node(n);
					else show_folder(n->parent, n);
				}
				return 1;
			}
			default: return Fl_Widget::handle(event);
		}
	}

private:
	struct Piece {
		Node *node;
		int depth;
		double from, to;  // degrees, anticlockwise from the right
	};

	void add(const Node &folder, double from, double to, int depth) {
		double angle = from;
		for (const auto &child : folder.children) {
			const double width = (to - from) * share(*child, folder);
			if (width < 1) break;  // the largest first: the rest are thinner
			pieces_.push_back({child.get(), depth, angle, angle + width});
			if (depth < RINGS) add(*child, angle, angle + width, depth + 1);
			angle += width;
		}
	}

	// the hue follows the angle, so a folder and what it holds look alike
	Fl_Color color_of(const Piece &p, const Node *chosen) const {
		const double hue = std::fmod((p.from + p.to) / 2, 360.0) / 60.0;
		double value = 0.95, saturation = 0.70 - 0.12 * (p.depth - 1);
		if (p.node->kind != Kind::Folder) saturation *= 0.45;
		if (p.node == chosen) value = 0.65, saturation = 0.95;
		const double c = value * saturation, m = value - c, mix = c * (1 - std::fabs(std::fmod(hue, 2.0) - 1));
		double r = 0, g = 0, b = 0;
		switch (static_cast<int>(hue) % 6) {
			case 0: r = c, g = mix; break;
			case 1: r = mix, g = c; break;
			case 2: g = c, b = mix; break;
			case 3: g = mix, b = c; break;
			case 4: r = mix, b = c; break;
			default: r = c, b = mix; break;
		}
		return fl_rgb_color(uchar((r + m) * 255), uchar((g + m) * 255), uchar((b + m) * 255));
	}

	Node *at(int X, int Y) const {
		const double dx = X - (x() + w() / 2), dy = (y() + h() / 2) - Y;
		const double radius = std::hypot(dx, dy);
		if (radius < inner_ || step_ <= 0) return nullptr;
		const int depth = static_cast<int>((radius - inner_) / step_) + 1;
		double angle = std::atan2(dy, dx) * 180 / std::numbers::pi;
		if (angle < 0) angle += 360;
		for (const Piece &p : pieces_)
			if (p.depth == depth && angle >= p.from && angle < p.to) return p.node;
		return nullptr;
	}

	void show_pointed(const Node *n);

	std::vector<Piece> pieces_;
	const Node *pointed_ = nullptr;
	double inner_ = 0, step_ = 0;
};

Rings *rings;

// ------------------------------------------------------------------ showing

void show_path() {
	set_label(path_line, in_view ? diskusage::printable(diskusage::path_of(*in_view)) : std::string());
}

void Rings::show_pointed(const Node *n) {
	if (!n) {
		show_path();
		return;
	}
	std::string text = n->kind == Kind::SmallFiles ? name_of(*n) : diskusage::printable(diskusage::path_of(*n));
	set_label(path_line, text + " — " + size_text(n->size));
}

void show_status() {
	if (!tree) {
		set_label(status_line, "");
		return;
	}
	std::string text = format(_("%s (files: %llu)"), size_text(in_view->size).c_str(),
	                          static_cast<unsigned long long>(in_view->files));
	if (volume.total)
		text += " · " + format(_("%s free of %s on this disk"), size_text(volume.free).c_str(),
		                       size_text(volume.total).c_str());
	if (unreadable)
		text += " · " + format(_("folders that cannot be read: %llu"), static_cast<unsigned long long>(unreadable));
	set_label(status_line, text);
}

void selection_changed() { rings->redraw(); }

void show_folder(Node *folder, const Node *choose) {
	in_view = folder;
	const int n = static_cast<int>(folder->children.size());
	list->select_all_rows(0);
	list->count(n);
	list->row_position(0);
	int row = 0;
	for (int i = 0; i < n; i++)
		if (folder->children[std::size_t(i)].get() == choose) row = i;
	if (n > 0) list->choose(row);
	rings->reset();
	show_path();
	show_status();
}

void activate_node(Node *node) {
	if (!node || job) return;
	if (node->kind == Kind::Folder) show_folder(node);
	else if (node->kind == Kind::Mount) start_scan(diskusage::path_of(*node));
}

// up in what was read; above its start, the folder above is scanned
void go_up() {
	if (!in_view || job) return;
	if (in_view->parent) {
		show_folder(in_view->parent, in_view);
		return;
	}
	const std::string above = std::filesystem::path(in_view->name).parent_path().string();
	if (!above.empty() && above != in_view->name) start_scan(above);
}

// ------------------------------------------------------------------ scanning

void set_busy(bool busy) {
	again_button->copy_label(busy ? _("&Stop") : _("Scan &again"));
	if (busy || !tree) up_button->deactivate();
	else up_button->activate();
	if (busy) list->deactivate(), rings->deactivate();
	else list->activate(), rings->activate();
}

// the folder of `tree` whose path is `path`, or the start
Node *find_folder(const std::string &path) {
	Node *node = tree.get();
	for (bool found = true; found;) {
		found = false;
		for (const auto &child : node->children) {
			if (child->kind != Kind::Folder) continue;
			const std::string p = diskusage::path_of(*child);
			if (path == p || path.starts_with(p + "/")) {
				node = child.get();
				found = true;
				break;
			}
		}
	}
	return node;
}

void poll_scan(void *) {
	if (!job) return;
	if (!job->done.load()) {
		set_label(status_line, format(_("Reading… %llu items, %s"),
		                              static_cast<unsigned long long>(job->progress.entries.load()),
		                              size_text(job->progress.bytes.load()).c_str()));
		Fl::repeat_timeout(0.15, poll_scan);
		return;
	}
	const std::shared_ptr<Job> finished = std::move(job);
	job.reset();
	if (!finished->result.root) {
		set_busy(false);
		show_path();
		show_status();
		edelib::alert(_("The folder cannot be read:\n%s\n%s"),
		              literal(diskusage::printable(finished->path)).c_str(),
		              std::strerror(finished->result.error));
		return;
	}
	in_view = nullptr;
	list->count(0);
	tree = std::move(finished->result.root);
	volume = finished->volume;
	unreadable = finished->result.unreadable;
	set_busy(false);
	show_folder(finished->show.empty() ? tree.get() : find_folder(finished->show));
	list->take_focus();
}

void stop_scan() {
	if (!job) return;
	job->progress.cancel = true;  // the thread ends by itself and nobody waits for it
	job.reset();
	Fl::remove_timeout(poll_scan);
	set_busy(false);
	show_path();
	if (tree) show_status();
	else set_label(status_line, _("Stopped."));
}

void start_scan(const std::string &path, const std::string &show) {
	stop_scan();
	auto next = std::make_shared<Job>();
	next->path = path;
	next->show = show;
	job = next;
	set_busy(true);
	set_label(path_line, diskusage::printable(path));
	std::thread([next] {
		next->result = diskusage::scan(next->path, next->progress);
		struct statvfs fs;
		if (next->result.root && statvfs(next->path.c_str(), &fs) == 0) {
			next->volume.total = std::uint64_t(fs.f_blocks) * fs.f_frsize;
			next->volume.free = std::uint64_t(fs.f_bavail) * fs.f_frsize;
		}
		next->done = true;
	}).detach();
	Fl::add_timeout(0.05, poll_scan);
}

std::string home() {
	const char *dir = std::getenv("HOME");
	return dir && *dir ? dir : "/";
}

// ------------------------------------------------------------------ actions

void home_cb(Fl_Widget *, void *) { start_scan(home()); }
void disk_cb(Fl_Widget *, void *) { start_scan("/"); }
void up_cb(Fl_Widget *, void *) { go_up(); }

void choose_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Choose a folder"));
	fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
	const std::string from = in_view ? diskusage::path_of(*in_view) : home();
	fc.directory(from.c_str());
	if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
	start_scan(fc.filename());
}

void again_cb(Fl_Widget *, void *) {
	if (job) stop_scan();
	else if (tree) start_scan(tree->name, diskusage::path_of(*in_view));
	else start_scan(home());
}

// the folder of the chosen row, or the one it is in for a file
std::string chosen_folder() {
	const Node *n = list->node(list->selected());
	if (!n) return in_view ? diskusage::path_of(*in_view) : std::string();
	const bool folder = n->kind == Kind::Folder || n->kind == Kind::Mount;
	return diskusage::path_of(folder ? *n : *n->parent);
}

void open_cb(Fl_Widget *, void *) {
	const std::string folder = chosen_folder();
	if (!folder.empty()) edelib::run_async("ede-launch %s", edelib::shell_quote(folder.c_str()).c_str());
}

void copy_cb(Fl_Widget *, void *) {
	const Node *n = list->node(list->selected());
	if (!n) return;
	const std::string path = diskusage::path_of(*n);
	Fl::copy(path.c_str(), static_cast<int>(path.size()), 1);
}

// keys that no widget took
int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::modal()) return 0;
	const int key = Fl::event_key();
	if (key == FL_F + 5) {
		if (!job) again_cb(nullptr, nullptr);
	} else if (key == FL_Escape && job) {
		stop_scan();
	} else if (Fl::event_state(FL_CTRL) && key == 'o') {
		choose_cb(nullptr, nullptr);
	} else if (Fl::event_state(FL_CTRL) && key == 'c') {
		copy_cb(nullptr, nullptr);
	} else {
		return 0;
	}
	return 1;
}

// ------------------------------------------------------------------ window

Fl_Box *text_line(int X, int Y, int W) {
	auto *box = new Fl_Box(X, Y, W, LINE);
	box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
	return box;
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Disk usage"));
	win->begin();
	auto *bar = new Fl_Group(0, GAP, WIN_W, BUTTON_H);
	int x = GAP;
	auto button = [&x](int w, const char *title, Fl_Callback *cb) {
		auto *b = new Fl_Button(x, GAP, w, BUTTON_H, title);
		b->callback(cb);
		x += w + GAP;
		return b;
	};
	edelib::button_icon(button(120, _("&Home folder"), home_cb), "go-home");
	edelib::button_icon(button(110, _("Whole &disk"), disk_cb), "drive-harddisk");
	edelib::button_icon(button(150, _("&Choose folder..."), choose_cb), "folder-open");
	up_button = button(70, _("&Up"), up_cb);
	edelib::button_icon(up_button, "go-up");
	again_button = button(130, _("Scan &again"), again_cb);
	edelib::button_icon(again_button, "view-refresh");
	auto *space = new Fl_Box(x, GAP, WIN_W - x, BUTTON_H);
	bar->resizable(space);
	bar->end();

	path_line = text_line(GAP, GAP + BUTTON_H + 4, WIN_W - 2 * GAP);
	path_line->labelfont(FL_HELVETICA_BOLD);

	const int top = GAP + BUTTON_H + 4 + LINE + 4, height = WIN_H - top - LINE - 4;
	auto *tile = new Fl_Tile(GAP, top, WIN_W - 2 * GAP, height);
	list = new List(GAP, top, LIST_W, height);
	rings = new Rings(GAP + LIST_W, top, WIN_W - 2 * GAP - LIST_W, height);
	tile->end();

	status_line = text_line(GAP, WIN_H - LINE - 2, WIN_W - 2 * GAP);

	context_menu = new Fl_Menu_Button(0, 0, 0, 0);
	context_menu->type(Fl_Menu_Button::POPUP3);
	context_menu->add(_("Open folder"), 0, open_cb);
	context_menu->add(_("Copy path"), 0, copy_cb);
	context_menu->hide();

	win->resizable(tile);
	win->size_range(660, 340);
	win->end();
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-diskusage");

	int first = 1;
	Fl::args(argc, argv, first);
	const bool help = first < argc && argv[first][0] == '-';
	if (help || argc - first > 1) {
		std::printf("%s", _("Usage: ede-diskusage [FOLDER]\n\nWhat takes the space of a folder (the home folder by default).\n"));
		return help && std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	std::string path = home();
	if (first < argc) {
		std::error_code error;
		const auto whole = std::filesystem::absolute(argv[first], error);
		path = (error ? std::filesystem::path(argv[first]) : whole).lexically_normal().string();
		while (path.size() > 1 && path.back() == '/') path.pop_back();
	}

	make_window();
	edelib::window_center_on_screen(win);
	win->show(1, argv);
	Fl::add_handler(shortcuts);
	start_scan(path);
	const int status = Fl::run();
	if (job) job->progress.cancel = true;
	return status;
}
