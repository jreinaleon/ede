// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-disks: disks and partitions, a front end of udisks2 on the system bus.

#include <edelib/ToolBar.h>
#include <edelib/Debug.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>
#include <edelib/SingleInstance.h>
#include <edelib/SizeFormat.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "dialogs.h"
#include "model.h"
#include "ops.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <sys/statvfs.h>
#include <vector>

using ui::literal;

namespace {

constexpr int WIN_W = 880, WIN_H = 560, GAP = 8, LINE = 24, BUTTON_H = 28;
constexpr int LIST_W = 240, RIGHT_X = LIST_W + 2 * GAP, RIGHT_W = WIN_W - RIGHT_X - GAP;
constexpr double SETTLE = 0.4;  // udisks sends its signals in bursts

constexpr const char *MATCH =
    "type='signal',sender='org.freedesktop.UDisks2',path_namespace='/org/freedesktop/UDisks2'";

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[1024];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

std::string size_text(std::uint64_t bytes) { return edelib::format_size(static_cast<double>(bytes)); }

std::string short_device(const std::string &device) { return device.substr(device.find_last_of('/') + 1); }

// ------------------------------------------------------------------ state

std::unique_ptr<sdbus::IConnection> bus;
std::unique_ptr<edelib::SdbusFltk> bus_loop;
std::unique_ptr<disks::Client> client;
sdbus::Slot changes, owner;

std::vector<disks::Disk> all;
std::vector<disks::Job> jobs;
std::vector<disks::Filesystem> types;
int selected_disk = -1, selected_item = -1;
bool reload_pending = false, loaded = false;
std::string working;  // what is being done, for the status line; empty: nothing
std::string notice;   // the result of the last action
std::string shown_job;  // the job whose progress is shown, and that Stop cancels

class Bar;
edelib::Window *win;
Fl_Hold_Browser *disk_list, *item_list;
Fl_Box *disk_info, *item_info, *status_line;
Fl_Button *table_button, *health_button, *eject_button, *power_button;
Fl_Button *use_button, *create_button, *format_button, *delete_button;
Fl_Button *resize_button, *label_button, *check_button, *repair_button;
Fl_Progress *progress;
Fl_Button *stop_button;
Bar *bar;

void refresh_view();
void reload();

// the D-Bus connection is served after every call: the answers come through the FLTK loop
void process() {
	if (bus_loop) bus_loop->process();
}

const disks::Disk *current_disk() {
	return selected_disk >= 0 && selected_disk < static_cast<int>(all.size())
	           ? &all[static_cast<std::size_t>(selected_disk)]
	           : nullptr;
}

const disks::Item *current_item() {
	const disks::Disk *d = current_disk();
	return d && selected_item >= 0 && selected_item < static_cast<int>(d->items.size())
	           ? &d->items[static_cast<std::size_t>(selected_item)]
	           : nullptr;
}

// ------------------------------------------------------------------ texts

std::string disk_title(const disks::Disk &d) {
	std::string name = d.name;
	if (name.empty()) name = d.backing_file.empty() ? short_device(d.device) : short_device(d.backing_file);
	if (d.no_medium) return format(_("%s (no medium)"), name.c_str());
	return name + " - " + size_text(d.size);
}

std::string contents(const disks::Item &i) {
	if (i.kind == disks::Kind::Free) return _("Free space");
	if (i.container) return _("Extended partition");
	if (i.usage.empty() && i.type.empty()) return _("Unknown or empty");
	std::string text = ui::type_name(i.type);
	if (i.type == "vfat" && !i.version.empty()) text += " (" + i.version + ")";
	if (i.encrypted) text += std::string(" - ") + (i.unlocked ? _("unlocked") : _("locked"));
	return text;
}

std::string mounted_at(const disks::Item &i) {
	std::string text;
	for (const auto &m : i.mounts) text += (text.empty() ? "" : ", ") + disks::printable(m);
	if (i.swap_active) text = _("in use as swap");
	return text;
}

std::string table_name(const disks::Disk &d) {
	if (d.table == "gpt") return "GPT";
	if (d.table == "dos") return "MBR";
	return _("none");
}

std::string error_text(const disks::Error &e) {
	if (e.name == disks::ERROR_INCONSISTENT)
		return _("The file system has errors, so it was not resized. Repair it first.");
	if (e.name.ends_with("NotAuthorized") || e.name.ends_with("NotAuthorizedCanObtain"))
		return _("You are not allowed to do this.");
	if (e.name.ends_with("DeviceBusy"))
		return _("The device is in use. Close the programs that use it and try again.");
	if (e.name.ends_with("ServiceUnknown") || e.name.ends_with("NameHasNoOwner"))
		return _("The disk service (udisks2) is not available.");
	std::string said = disks::printable(e.message);
	if (said.size() > 400) said.resize(400);
	return format(_("It did not work: %s"), said.c_str());
}

// ------------------------------------------------------------------ actions

// a message of its own: never from inside a D-Bus reply, which would stop the connection
void say(bool warning, const std::string &text) {
	auto *message = new std::pair<bool, std::string>(warning, text);
	Fl::add_timeout(0, [](void *p) {
		std::unique_ptr<std::pair<bool, std::string>> m(static_cast<std::pair<bool, std::string> *>(p));
		if (m->first) edelib::alert("%s", m->second.c_str());
		else edelib::message("%s", m->second.c_str());
	}, message);
}

// runs when an action ends
void finished(const std::string &done_text, std::optional<disks::Error> error) {
	working.clear();
	// the password window was closed: there is nothing to say
	if (error && error->name.ends_with("NotAuthorizedDismissed")) notice.clear();
	else if (error) {
		notice = error_text(*error);
		reload();
		refresh_view();
		say(true, notice);
		return;
	} else
		notice = done_text;
	reload();
	refresh_view();
}

disks::Done report(const std::string &done_text) {
	return [done_text](std::optional<disks::Error> error) { finished(done_text, std::move(error)); };
}

void begin(const std::string &what) {
	working = what;
	notice.clear();
	refresh_view();
}

/*
 * Runs a change on a disk (and one item of it) only if both are still what the user was
 * shown: a drive may have been swapped while a dialog was open, and /dev names are reused.
 */
void if_unchanged(const disks::Disk &disk, const disks::Item *item, const std::string &what,
                  std::function<void(const disks::Disk &, const disks::Item *)> change) {
	begin(what);
	const bool has_item = item != nullptr;
	const disks::Item shown_item = has_item ? *item : disks::Item();
	client->objects([disk, shown_item, has_item, change](std::optional<disks::Error> error,
	                                                     const disks::Objects &objects) {
		if (error) {
			finished({}, std::move(error));
			return;
		}
		for (const auto &now : disks::read_disks(objects)) {
			if (now.block != disk.block) continue;
			const disks::Item *found = has_item ? disks::find_item(now, shown_item) : nullptr;
			if (!disks::same_target(disk, now) || (has_item && (!found || !disks::same_target(shown_item, *found) ||
			                                                    found->busy != shown_item.busy)) ||
			    (!has_item && !now.idle()))
				break;
			change(now, found);
			return;
		}
		finished({}, disks::Error{"", _("The disk changed in the meantime, so nothing was done.")});
	});
	process();
}

// the name of what is about to be changed, for a question
std::string target(const disks::Disk &d, const disks::Item &i) {
	std::string text = format(_("%s, %s on %s"), short_device(i.device.empty() ? d.device : i.device).c_str(),
	                          size_text(i.size).c_str(), disk_title(d).c_str());
	std::string what = contents(i);
	if (!i.label.empty()) what += " \"" + i.label + "\"";
	return text + " (" + what + ")";
}

std::string boot_warning(const disks::Item &i) {
	return i.boot_config
	           ? std::string("\n") + _("It is used when the computer starts (fstab): it may not start properly.")
	           : std::string();
}

void use_cb(Fl_Widget *, void *) {
	const disks::Disk *d = current_disk();
	const disks::Item *i = current_item();
	if (!d || !i) return;
	const disks::Allowed a = disks::allowed(*d, *i);
	const std::string block = i->block;
	if (a.unmount) {
		begin(_("Unmounting..."));
		client->unmount(block, report(_("Unmounted: it is safe to use the space.")));
	} else if (a.mount) {
		begin(_("Mounting..."));
		client->mount(block, report(_("Mounted.")));
	} else if (a.unlock) {
		const char *pass = fl_password("%s", "", _("Password of the encrypted volume:"));
		if (!pass || !*pass) return;
		begin(_("Unlocking..."));
		client->unlock(block, pass, report(_("Unlocked.")));
	} else if (a.lock) {
		begin(_("Locking..."));
		client->lock(block, report(_("Locked.")));
	} else if (a.swap_off) {
		begin(_("Stopping swap..."));
		client->swap_off(block, report(_("Swap stopped.")));
	} else if (a.swap_on) {
		begin(_("Starting swap..."));
		client->swap_on(block, report(_("Swap started.")));
	}
	process();
}

void format_cb(Fl_Widget *, void *) {
	if (!current_disk() || !current_item()) return;
	// copies: the lists are read again while a dialog is open
	const disks::Disk d = *current_disk();
	const disks::Item i = *current_item();
	const auto choice = ui::ask_format(_("Format"), types, 0);
	if (!choice) return;
	const std::string question =
	    format(_("Format %s as %s?"), target(d, i).c_str(), ui::type_name(choice->format.type).c_str()) + "\n" +
	    _("Everything on it will be lost. This can't be undone.") + boot_warning(i);
	if (!ui::confirm(question, _("Format"))) return;
	if_unchanged(d, &i, _("Formatting..."), [f = choice->format](const disks::Disk &, const disks::Item *now) {
		client->format(now->block, f, report(_("Formatted.")));
	});
}

void create_cb(Fl_Widget *, void *) {
	if (!current_disk() || !current_item()) return;
	const disks::Disk d = *current_disk();
	const disks::Item hole = *current_item();
	const auto choice = ui::ask_format(_("New partition"), types, hole.size / disks::MiB);
	if (!choice) return;
	// everything it needs is in the free space: nothing is lost, so no second question
	if_unchanged(d, &hole, _("Creating the partition..."),
	             [c = *choice](const disks::Disk &now, const disks::Item *free) {
		             client->create_partition(now.block, free->offset, c.mib * disks::MiB, free->logical,
		                                      now.table == "dos", c.format, report(_("Partition created.")));
	             });
}

void delete_cb(Fl_Widget *, void *) {
	if (!current_disk() || !current_item()) return;
	const disks::Disk d = *current_disk();
	const disks::Item i = *current_item();
	const std::string question = format(_("Delete the partition %s?"), target(d, i).c_str()) + "\n" +
	                             _("Everything on it will be lost. This can't be undone.") + boot_warning(i);
	if (!ui::confirm(question, _("Delete"))) return;
	if_unchanged(d, &i, _("Deleting..."), [](const disks::Disk &, const disks::Item *now) {
		client->delete_partition(now->block, report(_("Partition deleted.")));
	});
}

const disks::Filesystem *filesystem_of(const std::string &type) {
	for (const auto &t : types)
		if (t.type == type) return &t;
	return nullptr;
}

void resize_cb(Fl_Widget *, void *) {
	if (!current_disk() || !current_item()) return;
	const disks::Disk d = *current_disk();
	const disks::Item i = *current_item();
	const disks::Filesystem *fs = filesystem_of(i.type);
	if (!fs) return;
	const disks::Allowed a = disks::allowed(d, i);
	const std::uint64_t now = i.size / disks::MiB;
	const std::uint64_t low = a.shrink && fs->shrink ? std::min<std::uint64_t>(16, now) : now;
	const std::uint64_t high = a.grow && fs->grow ? disks::max_size(d, i) / disks::MiB : now;
	const auto wanted = ui::ask_size(_("Resize"), now, low, high);
	if (!wanted || *wanted == now) return;
	const std::string question =
	    format(_("Change the size of %s to %llu MiB?"), target(d, i).c_str(),
	           static_cast<unsigned long long>(*wanted)) +
	    "\n" + _("Have a copy of your files: a power cut in the middle can destroy them.");
	if (!ui::confirm(question, _("Resize"))) return;
	const std::uint64_t to = *wanted * disks::MiB;
	if_unchanged(d, &i, _("Resizing..."), [to](const disks::Disk &, const disks::Item *item) {
		client->resize(item->block, item->type, item->size, to, report(_("Resized.")));
	});
}

void label_cb(Fl_Widget *, void *) {
	const disks::Item *i = current_item();
	if (!i) return;
	const std::string block = i->block, old = i->label;
	const char *name = fl_input("%s", old.c_str(), _("Name of the volume:"));
	if (!name) return;
	begin(_("Renaming..."));
	client->set_label(block, name, report(_("Renamed.")));
	process();
}

void check_cb(Fl_Widget *, void *) {
	const disks::Item *i = current_item();
	if (!i) return;
	begin(_("Checking..."));
	client->check(i->block, [](std::optional<disks::Error> error, bool clean) {
		const std::string result = clean ? _("The file system has no errors.")
		                                 : _("The file system has errors: use Repair.");
		const bool failed = error.has_value();
		finished(result, std::move(error));
		if (!failed) say(false, result);
	});
	process();
}

void repair_cb(Fl_Widget *, void *) {
	if (!current_disk() || !current_item()) return;
	const disks::Disk d = *current_disk();
	const disks::Item i = *current_item();
	const std::string question = format(_("Repair %s?"), target(d, i).c_str()) + "\n" +
	                             _("A repair changes the disk; with much damage some files may be lost.");
	if (!ui::confirm(question, _("Repair"))) return;
	if_unchanged(d, &i, _("Repairing..."), [](const disks::Disk &, const disks::Item *now) {
		client->repair(now->block, [](std::optional<disks::Error> error, bool repaired) {
			const std::string result = repaired ? _("The file system was repaired.")
			                                    : _("The file system could not be repaired.");
			const bool failed = error.has_value();
			finished(result, std::move(error));
			if (!failed) say(false, result);
		});
	});
}

void table_cb(Fl_Widget *, void *) {
	if (!current_disk()) return;
	const disks::Disk d = *current_disk();
	const auto type = ui::ask_table();
	if (!type) return;
	const std::string question =
	    format(_("Make a new partition table on %s (%s)?"), disk_title(d).c_str(), d.device.c_str()) + "\n" +
	    _("ALL partitions and files on the whole disk will be lost. This can't be undone.");
	if (!ui::confirm(question, _("Erase the disk"))) return;
	if_unchanged(d, nullptr, _("Making the partition table..."),
	             [t = *type](const disks::Disk &now, const disks::Item *) {
		             client->new_table(now.block, t, report(_("The disk is empty now.")));
	             });
}

void health_cb(Fl_Widget *, void *) {
	const disks::Disk *d = current_disk();
	if (!d || d->smart.kind == disks::SmartKind::None) return;
	const std::string drive = d->drive, name = disk_title(*d);
	ui::show_health(*client, drive, name, [drive]() -> const disks::Smart * {
		for (const auto &disk : all)
			if (disk.drive == drive) return &disk.smart;
		return nullptr;
	});
}

// unmounts and locks everything on the drive, one step after the other, then ejects it
void release(const std::string &drive, bool power_off) {
	for (const auto &d : all) {
		if (d.drive != drive) continue;
		// from the inside out: the last items are inside the first ones
		for (auto i = d.items.rbegin(); i != d.items.rend(); ++i) {
			auto next = [drive, power_off](std::optional<disks::Error> error) {
				if (error) {
					finished({}, std::move(error));
					return;
				}
				client->objects([drive, power_off](std::optional<disks::Error> e, const disks::Objects &objects) {
					if (e) {
						finished({}, std::move(e));
						return;
					}
					all = disks::read_disks(objects);
					release(drive, power_off);
				});
			};
			if (i->mounted()) {
				client->unmount(i->block, next);
				return;
			}
			if (i->swap_active) {
				client->swap_off(i->block, next);
				return;
			}
			if (i->encrypted && i->unlocked) {
				client->lock(i->block, next);
				return;
			}
		}
	}
	const auto done = report(_("The drive can be taken out."));
	if (power_off) client->power_off(drive, done);
	else client->eject(drive, done);
}

void eject_cb(Fl_Widget *, void *data) {
	const disks::Disk *d = current_disk();
	if (!d) return;
	const std::string drive = d->drive;
	begin(_("Taking the drive out..."));
	release(drive, data != nullptr);
	process();
}

void stop_cb(Fl_Widget *, void *) {
	if (shown_job.empty()) return;
	client->cancel_job(shown_job, [](std::optional<disks::Error> error) {
		if (error) say(true, error_text(*error));
	});
	process();
}

// ------------------------------------------------------------------ the bar

bool in_bar(const disks::Item &i) { return !i.container && (i.depth == 0 || i.logical); }

Fl_Color colour(const disks::Item &i) {
	if (i.kind == disks::Kind::Free) return fl_rgb_color(225, 225, 225);
	if (i.type.starts_with("ext")) return fl_rgb_color(150, 190, 240);
	if (i.type == "vfat" || i.type == "exfat") return fl_rgb_color(160, 220, 150);
	if (i.type == "ntfs") return fl_rgb_color(120, 215, 215);
	if (i.type == "btrfs" || i.type == "xfs" || i.type == "f2fs") return fl_rgb_color(195, 170, 240);
	if (i.type == "swap") return fl_rgb_color(245, 180, 130);
	if (i.encrypted) return fl_rgb_color(240, 215, 120);
	return fl_rgb_color(200, 190, 175);
}

class Bar : public Fl_Widget {
public:
	Bar(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	void draw() override {
		fl_draw_box(FL_FLAT_BOX, x(), y(), w(), h(), FL_BACKGROUND_COLOR);
		fl_push_clip(x(), y(), w(), h());
		for (const auto &[index, left, width] : places()) {
			const disks::Item &i = current_disk()->items[static_cast<std::size_t>(index)];
			const Fl_Color back = colour(i);
			fl_color(back);
			fl_rectf(left, y(), width, h());
			fl_color(index == selected_item ? FL_FOREGROUND_COLOR : fl_darker(back));
			fl_rect(left, y(), width, h());
			if (index == selected_item) fl_rect(left + 1, y() + 1, width - 2, h() - 2);
			fl_color(fl_contrast(FL_BLACK, back));
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE - 2);
			const std::string name = i.kind == disks::Kind::Free ? std::string(_("Free")) : short_device(i.device);
			const std::string text = literal(name + "\n" + size_text(i.size));
			if (width > 44) fl_draw(text.c_str(), left + 3, y(), width - 6, h(), FL_ALIGN_CENTER | FL_ALIGN_CLIP);
		}
		fl_pop_clip();
	}

	int handle(int event) override {
		if (event == FL_PUSH) {
			for (const auto &[index, left, width] : places())
				if (Fl::event_x() >= left && Fl::event_x() < left + width) {
					selected_item = index;
					refresh_view();
				}
			return 1;
		}
		return Fl_Widget::handle(event);
	}

private:
	struct Place {
		int index, left, width;
	};

	// in proportion to the size, but every part wide enough to be clicked
	std::vector<Place> places() const {
		std::vector<Place> out;
		const disks::Disk *d = current_disk();
		if (!d) return out;
		std::vector<int> shown;
		double total = 0;
		for (std::size_t n = 0; n < d->items.size(); n++)
			if (in_bar(d->items[n])) {
				shown.push_back(static_cast<int>(n));
				total += static_cast<double>(d->items[n].size);
			}
		if (shown.empty() || total <= 0) return out;
		const int least = std::min(24, w() / static_cast<int>(shown.size()));
		const int spare = w() - least * static_cast<int>(shown.size());
		double before = 0;
		int left = x();
		for (std::size_t n = 0; n < shown.size(); n++) {
			before += static_cast<double>(d->items[static_cast<std::size_t>(shown[n])].size);
			const int right = x() + least * static_cast<int>(n + 1) + static_cast<int>(spare * before / total);
			out.push_back({shown[n], left, right - left});
			left = right;
		}
		return out;
	}
};

// ------------------------------------------------------------------ view

void set_active(Fl_Widget *w, bool active) {
	if (active) w->activate();
	else w->deactivate();
}

void set_text(Fl_Widget *w, const std::string &text) {
	const std::string shown = literal(text);
	if (w->label() && shown == w->label()) return;
	w->copy_label(shown.c_str());
	w->window()->redraw();
}

// the lines of a browser are changed only when they differ, so it keeps its place
void fill(Fl_Hold_Browser *list, const std::vector<std::string> &lines, int selected) {
	bool same = list->size() == static_cast<int>(lines.size());
	for (std::size_t n = 0; same && n < lines.size(); n++)
		same = lines[n] == list->text(static_cast<int>(n) + 1);
	if (!same) {
		list->clear();
		for (const auto &line : lines) list->add(line.c_str());
	}
	if (list->value() != selected) {
		if (selected > 0) list->value(selected);
		else list->deselect();
	}
}

std::string disk_details(const disks::Disk &d) {
	std::string text = disk_title(d) + "\n" + format(_("Device: %s   Partition table: %s"), d.device.c_str(),
	                                                 table_name(d).c_str());
	if (!d.serial.empty()) text += "   " + format(_("Serial number: %s"), d.serial.c_str());
	text += "\n";
	if (!d.backing_file.empty()) text += format(_("Disk image: %s"), d.backing_file.c_str()) + " ";
	if (d.read_only) text += std::string(_("Read only.")) + " ";
	if (d.smart.kind != disks::SmartKind::None && d.smart.known) {
		text += d.smart.failing ? _("Health: THE DRIVE IS FAILING.") : _("Health: no failure reported.");
		if (d.smart.celsius > 0) text += " " + format(_("Temperature: %.0f °C."), d.smart.celsius);
	}
	return text;
}

std::string item_details(const disks::Item &i) {
	std::string text;
	if (i.kind == disks::Kind::Free)
		return format(_("%s not used by any partition."), size_text(i.size).c_str());
	text = i.device + "   " + contents(i);
	if (!i.label.empty()) text += "   " + format(_("Name: %s"), i.label.c_str());
	if (!i.part_name.empty()) text += "   " + format(_("Partition name: %s"), i.part_name.c_str());
	text += "\n";
	if (!i.uuid.empty()) text += "UUID: " + i.uuid + "\n";
	struct statvfs v;
	if (i.mounted() && statvfs(i.mounts.front().c_str(), &v) == 0 && v.f_blocks > 0) {
		const std::uint64_t total = static_cast<std::uint64_t>(v.f_blocks) * v.f_frsize;
		const std::uint64_t free = static_cast<std::uint64_t>(v.f_bavail) * v.f_frsize;
		const std::uint64_t used = total - static_cast<std::uint64_t>(v.f_bfree) * v.f_frsize;
		text += format(_("Used: %s. Free: %s. Total: %s."), size_text(used).c_str(), size_text(free).c_str(),
		               size_text(total).c_str()) + "\n";
	}
	if (i.busy == disks::Busy::System) text += _("Part of the running system: it can't be changed.");
	else if (i.mounted()) text += _("Unmount it to format, resize or delete it.");
	else if (i.swap_active) text += _("Stop the swap to change it.");
	else if (i.busy == disks::Busy::Open) text += _("In use (unlocked, or part of a set of disks): it can't be changed.");
	return text;
}

// a job of udisks on this disk, such as another program formatting it: self tests do not count
bool busy_with(const disks::Disk &d) {
	auto mine = [&](const std::string &object) {
		if (object == d.block || object == d.drive) return true;
		return std::any_of(d.items.begin(), d.items.end(),
		                   [&](const disks::Item &i) { return i.block == object; });
	};
	return std::any_of(jobs.begin(), jobs.end(), [&](const disks::Job &j) {
		return !j.operation.ends_with("selftest") && std::any_of(j.objects.begin(), j.objects.end(), mine);
	});
}

void show_status() {
	const disks::Job *job = nullptr;
	for (const auto &j : jobs)
		if (!job || j.progress >= 0) job = &j;
	std::string text = !working.empty() ? working : notice;
	if (working.empty() && job) text = _("The disks are busy...");
	if (loaded && all.empty() && text.empty()) text = _("No disks found.");
	set_text(status_line, text);
	if (job && job->progress >= 0) {
		progress->value(static_cast<float>(job->progress * 100));
		progress->show();
	} else
		progress->hide();
	shown_job = job && job->cancelable ? job->path : std::string();
	if (!shown_job.empty()) stop_button->show();
	else stop_button->hide();
}

void refresh_view() {
	std::vector<std::string> lines;
	for (const auto &d : all) lines.push_back(disk_title(d));
	fill(disk_list, lines, selected_disk + 1);

	const disks::Disk *d = current_disk();
	lines.clear();
	if (d)
		for (const auto &i : d->items) {
			std::string device = i.kind == disks::Kind::Free ? std::string("-") : short_device(i.device);
			if (i.depth > 0) device = "  " + device;
			lines.push_back(device + "\t" + contents(i) + "\t" + i.label + "\t" + size_text(i.size) + "\t" +
			                mounted_at(i));
		}
	fill(item_list, lines, selected_item + 1);
	set_text(disk_info, d ? disk_details(*d) : std::string());
	const disks::Item *i = current_item();
	set_text(item_info, i ? item_details(*i) : d && d->no_medium ? std::string(_("No medium in the drive."))
	                                                              : std::string());
	bar->redraw();

	const bool free = working.empty() && !(d && busy_with(*d));
	disks::Allowed a;
	if (d && i) a = disks::allowed(*d, *i);
	const char *use = a.unmount ? _("Un&mount") : a.mount ? _("&Mount") : a.unlock ? _("&Unlock...")
	                  : a.lock ? _("&Lock") : a.swap_off ? _("Stop s&wap") : a.swap_on ? _("Start s&wap")
	                                                                                  : _("&Mount");
	if (!use_button->label() || std::strcmp(use_button->label(), use) != 0) {
		use_button->label(use);
		use_button->redraw();
	}
	set_active(use_button, free && (a.unmount || a.mount || a.unlock || a.lock || a.swap_off || a.swap_on));
	set_active(create_button, free && a.create);
	set_active(format_button, free && a.format);
	set_active(delete_button, free && a.erase);
	const disks::Filesystem *fs = i ? filesystem_of(i->type) : nullptr;
	set_active(resize_button, free && fs && ((a.grow && fs->grow) || (a.shrink && fs->shrink)));
	set_active(label_button, free && a.label);
	set_active(check_button, free && a.check && fs && fs->check);
	set_active(repair_button, free && a.repair && fs && fs->repair);

	set_active(table_button, free && d && !d->no_medium && !d->read_only && !d->optical && d->idle());
	set_active(health_button, d && d->smart.kind != disks::SmartKind::None);
	const bool system = d && std::any_of(d->items.begin(), d->items.end(),
	                                     [](const disks::Item &item) { return item.busy == disks::Busy::System; });
	set_active(eject_button, free && d && d->ejectable && !system);
	set_active(power_button, free && d && d->can_power_off && d->removable && !system);
	show_status();
}

// ------------------------------------------------------------------ reading

// keeps the same disk and part selected across a new reading
void take(std::vector<disks::Disk> now) {
	std::string block;
	disks::Item item;
	bool had_item = false;
	if (const disks::Disk *d = current_disk()) block = d->block;
	if (const disks::Item *i = current_item()) {
		item = *i;
		had_item = true;
	}
	all = std::move(now);
	selected_disk = all.empty() ? -1 : 0;
	for (std::size_t n = 0; n < all.size(); n++)
		if (all[n].block == block) selected_disk = static_cast<int>(n);
	selected_item = -1;
	if (const disks::Disk *d = current_disk()) {
		if (had_item && d->block == block)
			if (const disks::Item *i = disks::find_item(*d, item))
				selected_item = static_cast<int>(i - d->items.data());
		// what was made in a hole starts where the hole did
		if (selected_item < 0 && had_item && d->block == block && item.kind == disks::Kind::Free)
			for (std::size_t n = 0; n < d->items.size(); n++)
				if (d->items[n].offset == item.offset) selected_item = static_cast<int>(n);
		if (selected_item < 0 && !d->items.empty()) selected_item = 0;
	}
}

void read_now(void *) {
	reload_pending = false;
	client->objects([](std::optional<disks::Error> error, const disks::Objects &objects) {
		loaded = true;
		if (error) {
			notice = error_text(*error);
			take({});
			jobs.clear();
		} else {
			take(disks::read_disks(objects));
			jobs = disks::read_jobs(objects);
		}
		refresh_view();
	});
	process();
}

void reload() {
	if (!client || reload_pending) return;
	reload_pending = true;
	Fl::add_timeout(SETTLE, read_now);
}

void connect() {
	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<disks::Client>(*bus, [](double seconds, std::function<void()> then) {
			auto *call = new std::function<void()>(std::move(then));
			Fl::add_timeout(seconds, [](void *p) {
				std::unique_ptr<std::function<void()>> owned(static_cast<std::function<void()> *>(p));
				(*owned)();
				process();
			}, call);
		});
		changes = bus->addMatch(MATCH, [](sdbus::Message) { reload(); }, sdbus::return_slot);
		owner = bus->addMatch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
		                      "arg0='org.freedesktop.UDisks2'",
		                      [](sdbus::Message) { reload(); }, sdbus::return_slot);
		bus_loop = std::make_unique<edelib::SdbusFltk>(*bus);
		// asking starts the service if it is not running
		read_now(nullptr);
		client->filesystems([](const std::vector<disks::Filesystem> &found) {
			types = found;
			refresh_view();
		});
		process();
	} catch (const sdbus::Error &e) {
		E_WARNING(_("Unable to reach the disk service: %s\n"), e.getMessage().c_str());
		notice = _("The disk service (udisks2) is not available.");
	}
}

// ------------------------------------------------------------------ window

void disk_cb(Fl_Widget *, void *) {
	if (disk_list->value() == 0) disk_list->value(selected_disk + 1);
	if (disk_list->value() - 1 != selected_disk) {
		selected_disk = disk_list->value() - 1;
		const disks::Disk *d = current_disk();
		selected_item = d && !d->items.empty() ? 0 : -1;
	}
	refresh_view();
}

void item_cb(Fl_Widget *, void *) {
	if (item_list->value() > 0) selected_item = item_list->value() - 1;
	refresh_view();
}

void close_cb(Fl_Widget *, void *) {
	if (!working.empty() &&
	    !ui::confirm(_("An operation is still running. The current step goes on without the window. Close it?"),
	                 _("Close")))
		return;
	win->hide();
}

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	if (Fl::event_key() == FL_F + 5) {
		reload();
		return 1;
	}
	return 0;
}

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb, void *data = nullptr) {
	auto *b = new Fl_Button(x, y, w, BUTTON_H, label);
	b->callback(cb, data);
	b->deactivate();
	return b;
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Disks"));
	win->begin();
	const int bottom = WIN_H - LINE - GAP;

	disk_list = new Fl_Hold_Browser(GAP, GAP, LIST_W, bottom - 2 * GAP);
	disk_list->format_char(0);
	disk_list->column_char(0);
	disk_list->callback(disk_cb);

	auto *right = new Fl_Group(RIGHT_X, 0, RIGHT_W, bottom);
	int y = GAP;
	disk_info = new Fl_Box(RIGHT_X, y, RIGHT_W, 3 * LINE);
	disk_info->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);
	y += 3 * LINE + 4;

	const int quarter = (RIGHT_W - 3 * GAP) / 4;
	auto column = [&](int n) { return RIGHT_X + n * (quarter + GAP); };
	auto *disk_row = new Fl_Group(RIGHT_X, y, RIGHT_W, BUTTON_H);
	table_button = button(column(0), y, quarter, _("New partition &table..."), table_cb);
	health_button = button(column(1), y, quarter, _("&Health..."), health_cb);
	edelib::button_icon(health_button, "help-about");
	eject_button = button(column(2), y, quarter, _("E&ject"), eject_cb);
	edelib::button_icon(eject_button, "media-eject");
	power_button = button(column(3), y, quarter, _("Power o&ff"), eject_cb, win);
	edelib::button_icon(power_button, "system-shutdown");
	disk_row->end();
	y += BUTTON_H + GAP;

	bar = new Bar(RIGHT_X, y, RIGHT_W, 46);
	y += 46 + GAP;

	const int details_h = 4 * LINE, rows_h = 2 * BUTTON_H + GAP;
	const int list_h = bottom - y - details_h - rows_h - 2 * GAP;
	item_list = new Fl_Hold_Browser(RIGHT_X, y, RIGHT_W, list_h);
	static const int widths[] = {90, 150, 110, 90, 0};
	item_list->column_widths(widths);
	item_list->format_char(0);
	item_list->callback(item_cb);
	y += list_h + GAP;

	item_info = new Fl_Box(RIGHT_X, y, RIGHT_W, details_h);
	item_info->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	y += details_h + GAP;

	auto *first = new Fl_Group(RIGHT_X, y, RIGHT_W, BUTTON_H);
	use_button = button(column(0), y, quarter, _("&Mount"), use_cb);
	edelib::button_icon(use_button, "drive-harddisk");
	create_button = button(column(1), y, quarter, _("&New partition..."), create_cb);
	edelib::button_icon(create_button, "list-add");
	format_button = button(column(2), y, quarter, _("F&ormat..."), format_cb);
	edelib::button_icon(format_button, "edit-clear");
	delete_button = button(column(3), y, quarter, _("&Delete..."), delete_cb);
	edelib::button_icon(delete_button, "edit-delete");
	first->end();
	y += BUTTON_H + GAP;
	auto *second = new Fl_Group(RIGHT_X, y, RIGHT_W, BUTTON_H);
	resize_button = button(column(0), y, quarter, _("Resi&ze..."), resize_cb);
	label_button = button(column(1), y, quarter, _("Rena&me..."), label_cb);
	edelib::button_icon(label_button, "document-edit");
	check_button = button(column(2), y, quarter, _("Chec&k"), check_cb);
	repair_button = button(column(3), y, quarter, _("Re&pair..."), repair_cb);
	second->end();
	right->resizable(item_list);
	right->end();

	auto *status = new Fl_Group(0, bottom, WIN_W, LINE + GAP);
	status_line = new Fl_Box(GAP, bottom, WIN_W - 300, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	progress = new Fl_Progress(WIN_W - 290, bottom + 3, 180, LINE - 6);
	progress->maximum(100);
	progress->selection_color(FL_SELECTION_COLOR);
	progress->hide();
	stop_button = new Fl_Button(WIN_W - 100 - GAP, bottom, 100, LINE, _("Stop"));
	edelib::button_icon(stop_button, "process-stop");
	stop_button->callback(stop_cb);
	stop_button->hide();
	status->resizable(status_line);
	status->end();

	win->resizable(right);
	win->size_range(WIN_W, WIN_H);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-disks");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-disks\n\nThe disks and partitions of the computer.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-disks", argc, argv)) return 0;

	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	disk_list->take_focus();
	refresh_view();
	connect();
	refresh_view();
	const int result = Fl::run();

	// the connection goes before the library's own statics
	bus_loop.reset();
	changes.reset();
	owner.reset();
	client.reset();
	bus.reset();
	return result;
}
