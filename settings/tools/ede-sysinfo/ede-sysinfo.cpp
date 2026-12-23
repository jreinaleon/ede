// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-sysinfo: what this computer and its system are. It only reads.

#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/SizeFormat.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "info.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Ede.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <sys/utsname.h>
#include <unistd.h>

namespace {

using sysinfo::Row;
using edelib::format_size;

constexpr int WIN_W = 640, WIN_H = 460, GAP = 8, TAB_H = 24, BUTTON_H = 28, BUTTON_W = 130;
constexpr int NAME_W = 190;
constexpr int TOOL_TIMEOUT_MS = 4000;
constexpr double COPIED_TIME = 3.0;

enum { OVERVIEW, DISKS, DEVICES, NETWORK, PAGES };

edelib::Window *win;
Fl_Tabs *tabs;
Fl_Group *pages[PAGES];
Fl_Hold_Browser *lists[PAGES];
Fl_Box *status_line;
std::vector<Row> rows[PAGES];

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[512];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

// ------------------------------------------------------------------ what each page says

void heading(int page, const char *text) { rows[page].push_back({text, "", true, false}); }

void add(int page, const std::string &name, const std::string &value, bool personal = false) {
	if (!value.empty()) rows[page].push_back({name, value, false, personal});
}

std::string file_line(const std::string &path) { return sysinfo::printable(sysinfo::read_file(path)); }

// what the makers of a computer write when they have nothing to say
std::string dmi(const char *name) {
	const std::string value = file_line(std::string("/sys/class/dmi/id/") + name);
	for (const char *empty : {"To Be Filled By O.E.M.", "To be filled by O.E.M.", "System manufacturer",
	                          "System Product Name", "System Version", "Default string", "Not Specified",
	                          "Not Applicable", "None", "O.E.M."})
		if (value == empty) return {};
	return value;
}

std::string joined(const std::string &a, const std::string &b) {
	return a.empty() ? b : b.empty() ? a : a + " " + b;
}

std::string uptime_text(std::uint64_t seconds) {
	const unsigned days = static_cast<unsigned>(seconds / 86400);
	const unsigned hours = static_cast<unsigned>(seconds / 3600 % 24);
	const unsigned minutes = static_cast<unsigned>(seconds / 60 % 60);
	if (days) return format(_("%u days, %u h %u min"), days, hours, minutes);
	return format(_("%u h %u min"), hours, minutes);
}

void overview(const std::vector<sysinfo::PciDevice> &pci, sysinfo::Run pci_run) {
	heading(OVERVIEW, _("System"));
	std::string os = sysinfo::read_file("/etc/os-release");
	if (os.empty()) os = sysinfo::read_file("/usr/lib/os-release");
	auto release = sysinfo::parse_os_release(os);
	std::string name = release["PRETTY_NAME"];
	if (name.empty()) name = joined(release["NAME"], release["VERSION"]);
	add(OVERVIEW, _("Operating system"), name);
	struct utsname u{};
	const bool have_uname = uname(&u) == 0;
	if (have_uname) add(OVERVIEW, _("Kernel"), joined(u.sysname, u.release));
	add(OVERVIEW, _("Desktop"), "EDE " EDE_SERIES);
	char host[256] = {};
	if (gethostname(host, sizeof(host) - 1) == 0) add(OVERVIEW, _("Computer name"), sysinfo::printable(host), true);
	const std::string up = sysinfo::read_file("/proc/uptime");
	if (!up.empty()) add(OVERVIEW, _("Running for"), uptime_text(sysinfo::parse_number(up)));

	const auto cpu = sysinfo::parse_cpuinfo(sysinfo::read_file("/proc/cpuinfo"));

	heading(OVERVIEW, _("Computer"));
	add(OVERVIEW, _("Manufacturer"), dmi("sys_vendor"));
	add(OVERVIEW, _("Model"), dmi("product_name"));
	add(OVERVIEW, _("Mainboard"), joined(dmi("board_vendor"), dmi("board_name")));
	add(OVERVIEW, _("Firmware"), joined(dmi("bios_version"), dmi("bios_date")));
	add(OVERVIEW, _("Firmware type"), access("/sys/firmware/efi", F_OK) == 0 ? "UEFI" : "BIOS");
	if (cpu.virtual_machine) add(OVERVIEW, _("Virtual machine"), _("Yes"));

	heading(OVERVIEW, _("Processor"));
	add(OVERVIEW, _("Model"), cpu.model);
	if (have_uname) add(OVERVIEW, _("Architecture"), u.machine);
	if (cpu.cores) add(OVERVIEW, _("Cores"), std::to_string(cpu.cores));
	if (cpu.threads) add(OVERVIEW, _("Threads"), std::to_string(cpu.threads));
	const std::string khz = file_line("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
	if (const auto max = sysinfo::parse_number(khz)) add(OVERVIEW, _("Highest frequency"), format("%.2f GHz", max / 1e6));

	heading(OVERVIEW, _("Memory"));
	auto memory = sysinfo::parse_meminfo(sysinfo::read_file("/proc/meminfo"));
	if (memory.count("MemTotal")) add(OVERVIEW, _("Installed, usable"), format_size(memory["MemTotal"]));
	if (memory.count("MemAvailable")) add(OVERVIEW, _("Available"), format_size(memory["MemAvailable"]));
	add(OVERVIEW, _("Swap"), memory["SwapTotal"] ? format_size(memory["SwapTotal"]) : _("None"));

	heading(OVERVIEW, _("Graphics"));
	bool any = false;
	for (const auto &d : pci) {
		if (!d.graphics) continue;
		any = true;
		add(OVERVIEW, _("Card"), joined(d.vendor, d.name));
		add(OVERVIEW, _("Driver"), d.driver.empty() ? _("None") : d.driver);
	}
	if (pci_run == sysinfo::Run::missing) add(OVERVIEW, _("Card"), _("Unknown: lspci is not installed (pciutils)"));
	else if (!any) add(OVERVIEW, _("Card"), _("No graphics card found on the PCI bus"));
}

void disks() {
	heading(DISKS, _("Disks"));
	const auto found = sysinfo::read_disks("/sys/block");
	for (const auto &d : found) {
		std::string what = format_size(d.size) + ", " +
		                   (d.removable ? _("removable") : d.rotational ? _("hard disk") : _("solid state"));
		if (!d.model.empty()) what = d.model + ", " + what;
		add(DISKS, d.name, what);
	}
	if (found.empty()) add(DISKS, _("Disks"), _("None found"));

	heading(DISKS, _("Filesystems"));
	for (const auto &m : sysinfo::parse_mounts(sysinfo::read_file("/proc/self/mounts"))) {
		const auto use = sysinfo::usage(m.point);
		if (!use) continue;
		add(DISKS, sysinfo::printable(m.point),
		    format(_("%s used of %s (%s on %s)"), format_size(use->used).c_str(), format_size(use->total).c_str(),
		           sysinfo::printable(m.type).c_str(), sysinfo::printable(m.source).c_str()));
	}
}

void devices(const std::vector<sysinfo::PciDevice> &pci, sysinfo::Run pci_run) {
	heading(DEVICES, _("PCI devices"));
	for (const auto &d : pci) {
		std::string what = joined(d.vendor, d.name);
		if (!d.driver.empty()) what += " [" + d.driver + "]";
		add(DEVICES, d.kind, what);
	}
	if (pci_run == sysinfo::Run::missing) add(DEVICES, _("Unknown"), _("lspci is not installed (pciutils)"));
	else if (pci_run == sysinfo::Run::failed) add(DEVICES, _("Unknown"), _("lspci could not read the devices"));
	else if (pci.empty()) add(DEVICES, _("PCI devices"), _("None found"));

	heading(DEVICES, _("USB devices"));
	std::string out;
	const auto usb_run = sysinfo::run_tool({"lsusb"}, TOOL_TIMEOUT_MS, out);
	const auto usb = sysinfo::parse_lsusb(out);
	for (const auto &d : usb) add(DEVICES, d.id, d.name.empty() ? _("Unnamed device") : d.name);
	if (usb_run == sysinfo::Run::missing) add(DEVICES, _("Unknown"), _("lsusb is not installed (usbutils)"));
	else if (usb_run == sysinfo::Run::failed) add(DEVICES, _("Unknown"), _("lsusb could not read the devices"));
	else if (usb.empty()) add(DEVICES, _("USB devices"), _("None found"));
}

void network() {
	heading(NETWORK, _("Network interfaces"));
	const auto found = sysinfo::read_interfaces();
	for (const auto &i : found) {
		add(NETWORK, i.name, i.up ? _("Connected") : _("Not connected"));
		add(NETWORK, "    MAC", i.mac, true);
		for (const auto &address : i.addresses) add(NETWORK, std::string("    ") + _("Address"), address, true);
	}
	if (found.empty()) add(NETWORK, _("Network interfaces"), _("None found"));
}

// ------------------------------------------------------------------ window

// "@." ends FLTK's format codes, so a name that begins with '@' stays as it is
void fill(int page) {
	Fl_Hold_Browser *list = lists[page];
	const int chosen = list->value(), top = list->topline();
	list->clear();
	for (const auto &row : rows[page]) {
		const std::string line = row.heading ? "@b@." + row.name : "@.    " + row.name + "\t@." + row.value;
		list->add(line.c_str());
	}
	if (chosen > 0 && chosen <= list->size()) list->value(chosen);
	if (top > 0 && top <= list->size()) list->topline(top);
}

void reload() {
	for (auto &page : rows) page.clear();
	std::string out;
	const auto pci_run = sysinfo::run_tool({"lspci", "-vmmk", "-nn"}, TOOL_TIMEOUT_MS, out);
	const auto pci = sysinfo::parse_lspci(out);
	overview(pci, pci_run);
	disks();
	devices(pci, pci_run);
	network();
	for (int p = 0; p < PAGES; p++) fill(p);
}

int current_page() {
	for (int p = 0; p < PAGES; p++)
		if (tabs->value() == pages[p]) return p;
	return OVERVIEW;
}

void say(const std::string &text) {
	status_line->copy_label(text.c_str());
	win->redraw();
}

void say_nothing(void *) { say(""); }

void copy_text(const std::string &text, const char *done) {
	Fl::copy(text.c_str(), static_cast<int>(text.size()), 1);
	say(done);
	Fl::remove_timeout(say_nothing);
	Fl::add_timeout(COPIED_TIME, say_nothing);
}

void copy_line() {
	const int page = current_page();
	const int n = lists[page]->value();
	if (n < 1 || n > static_cast<int>(rows[page].size())) return;
	Row row = rows[page][static_cast<std::size_t>(n - 1)];
	row.personal = false;  // chosen by hand
	const auto first = row.name.find_first_not_of(' ');
	row.name.erase(0, first);
	copy_text(sysinfo::report({row}), _("Line copied."));
}

// everything but what identifies the computer and its network, to paste in a report
void copy_cb(Fl_Widget *, void *) {
	std::vector<Row> all;
	for (const auto &page : rows) all.insert(all.end(), page.begin(), page.end());
	copy_text(sysinfo::report(all), _("Copied, without computer name or addresses."));
}

void refresh_cb(Fl_Widget *, void *) {
	reload();
	say("");
}

void close_cb(Fl_Widget *, void *) { win->hide(); }

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	if (Fl::event_key() == FL_F + 5) {
		refresh_cb(nullptr, nullptr);
		return 1;
	}
	if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'c') {
		copy_line();
		return 1;
	}
	return 0;
}

void make_window() {
	static const int widths[] = {NAME_W, 0};

	win = new edelib::Window(WIN_W, WIN_H, _("System information"));
	win->begin();

	const int tabs_h = WIN_H - 3 * GAP - BUTTON_H;
	tabs = new Fl_Tabs(GAP, GAP, WIN_W - 2 * GAP, tabs_h);
	const char *titles[PAGES] = {_("Overview"), _("Storage"), _("Devices"), _("Network")};
	for (int p = 0; p < PAGES; p++) {
		pages[p] = new Fl_Group(GAP, GAP + TAB_H, WIN_W - 2 * GAP, tabs_h - TAB_H, titles[p]);
		lists[p] = new Fl_Hold_Browser(2 * GAP, 2 * GAP + TAB_H, WIN_W - 4 * GAP, tabs_h - TAB_H - 2 * GAP);
		lists[p]->column_widths(widths);
		lists[p]->column_char('\t');
		pages[p]->resizable(lists[p]);
		pages[p]->end();
	}
	tabs->end();
	tabs->resizable(pages[OVERVIEW]);

	const int y = WIN_H - GAP - BUTTON_H;
	auto *buttons = new Fl_Group(0, y, WIN_W, BUTTON_H);
	status_line = new Fl_Box(GAP, y, WIN_W - 3 * BUTTON_W - 5 * GAP, BUTTON_H);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	auto *copy = new Fl_Button(WIN_W - 3 * BUTTON_W - 3 * GAP, y, BUTTON_W, BUTTON_H, _("&Copy all"));
	edelib::button_icon(copy, "edit-copy");
	copy->callback(copy_cb);
	auto *refresh = new Fl_Button(WIN_W - 2 * BUTTON_W - 2 * GAP, y, BUTTON_W, BUTTON_H, _("&Refresh"));
	edelib::button_icon(refresh, "view-refresh");
	refresh->callback(refresh_cb);
	auto *close = new Fl_Button(WIN_W - BUTTON_W - GAP, y, BUTTON_W, BUTTON_H, _("C&lose"));
	close->callback(close_cb);
	buttons->resizable(status_line);
	buttons->end();

	win->resizable(tabs);
	win->size_range(560, 320);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-sysinfo");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-sysinfo\n\nWhat this computer and its system are.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-sysinfo", argc, argv)) return 0;

	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	lists[OVERVIEW]->take_focus();
	reload();
	return Fl::run();
}
