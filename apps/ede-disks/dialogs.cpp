// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dialogs.h"

#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <config.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace ui {

namespace {

constexpr int PAD = 10, LINE = 26, BUTTON_W = 110, BUTTON_H = 28;

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[512];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

// runs a dialog until it is closed; true if it was accepted
struct Modal {
	std::unique_ptr<Fl_Double_Window> window;
	bool accepted = false;

	Modal(int w, int h, const char *title) : window(new Fl_Double_Window(w, h)) {
		window->copy_label(title);
		window->set_modal();
	}

	static void accept_cb(Fl_Widget *, void *p) {
		auto *self = static_cast<Modal *>(p);
		self->accepted = true;
		self->window->hide();
	}
	static void cancel_cb(Fl_Widget *, void *p) { static_cast<Modal *>(p)->window->hide(); }

	bool run() {
		window->end();
		window->callback(cancel_cb, this);
		window->hotspot(window.get());
		window->show();
		while (window->shown()) Fl::wait();
		return accepted;
	}
};

// text of a box, wrapped, '@' being just a character
Fl_Box *text_box(int x, int y, int w, int h, const std::string &text) {
	auto *box = new Fl_Box(x, y, w, h);
	box->copy_label(literal(text).c_str());
	box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	return box;
}

std::uint64_t number(const Fl_Int_Input *input) { return std::strtoull(input->value(), nullptr, 10); }

}  // namespace

std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

std::string type_name(const std::string &type) {
	if (type == "ext2") return "Ext2";
	if (type == "ext3") return "Ext3";
	if (type == "ext4") return "Ext4";
	if (type == "btrfs") return "Btrfs";
	if (type == "xfs") return "XFS";
	if (type == "f2fs") return "F2FS";
	if (type == "vfat") return "FAT";
	if (type == "exfat") return "exFAT";
	if (type == "ntfs") return "NTFS";
	if (type == "swap") return _("Swap");
	if (type == "crypto_LUKS") return _("Encrypted (LUKS)");
	if (type == "LVM2_member") return _("LVM volume");
	if (type == "linux_raid_member") return _("RAID member");
	return type;
}

bool confirm(const std::string &question, const std::string &action) {
	Modal m(460, 200, _("Please confirm"));
	text_box(PAD, PAD, 440, 200 - 3 * PAD - BUTTON_H, question);
	auto *yes = new Fl_Button(460 - 2 * BUTTON_W - 2 * PAD - 40, 200 - PAD - BUTTON_H, BUTTON_W + 40, BUTTON_H);
	yes->copy_label(action.c_str());
	yes->callback(Modal::accept_cb, &m);
	auto *no = new Fl_Return_Button(460 - BUTTON_W - PAD, 200 - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	no->callback(Modal::cancel_cb, &m);
	no->take_focus();
	return m.run();
}

std::optional<FormatChoice> ask_format(const char *title, const std::vector<disks::Filesystem> &types,
                                       std::uint64_t max_mib) {
	std::vector<std::string> offered;
	for (const auto &t : types)
		if (t.format) offered.push_back(t.type);
	const bool sized = max_mib > 0;
	if (sized) offered.emplace_back();  // a partition without file system
	if (offered.empty()) {
		edelib::alert("%s", _("No file system can be made: the tools for it are not installed."));
		return std::nullopt;
	}

	const int w = 440, label = 150, field = w - label - 2 * PAD;
	const int h = (sized ? 9 : 8) * (LINE + 6) + BUTTON_H + 2 * PAD;
	for (;;) {
		Modal m(w, h, title);
		int y = PAD;
		Fl_Int_Input *size = nullptr;
		if (sized) {
			size = new Fl_Int_Input(label + PAD, y, field, LINE, _("Size (MiB):"));
			size->value(std::to_string(max_mib).c_str());
			y += LINE + 6;
		}
		auto *type = new Fl_Choice(label + PAD, y, field, LINE, _("File system:"));
		for (const auto &t : offered) {
			const std::string name = t.empty() ? std::string(_("None")) : type_name(t);
			// Fl_Choice reads '/' as a submenu: no name has one
			type->add(name.c_str());
		}
		type->value(0);
		y += LINE + 6;
		auto *name = new Fl_Input(label + PAD, y, field, LINE, _("Name:"));
		y += LINE + 6;
		auto *encrypt = new Fl_Check_Button(label + PAD, y, field, LINE, _("Protect with a password"));
		y += LINE + 6;
		auto *pass = new Fl_Secret_Input(label + PAD, y, field, LINE, _("Password:"));
		y += LINE + 6;
		auto *again = new Fl_Secret_Input(label + PAD, y, field, LINE, _("Repeat password:"));
		y += LINE + 6;
		auto *wipe = new Fl_Check_Button(label + PAD, y, field, LINE, _("Overwrite old data (slow)"));
		y += LINE + 6;
		text_box(PAD, y, w - 2 * PAD, LINE + 6,
		         _("A lost password can't be recovered."));
		auto toggle = [](Fl_Widget *check, void *p) {
			auto *fields = static_cast<std::pair<Fl_Widget *, Fl_Widget *> *>(p);
			if (static_cast<Fl_Check_Button *>(check)->value()) {
				fields->first->activate();
				fields->second->activate();
			} else {
				fields->first->deactivate();
				fields->second->deactivate();
			}
		};
		std::pair<Fl_Widget *, Fl_Widget *> secrets{pass, again};
		encrypt->callback(toggle, &secrets);
		pass->deactivate();
		again->deactivate();
		auto *ok = new Fl_Button(w - 2 * BUTTON_W - 2 * PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("&Continue"));
		ok->callback(Modal::accept_cb, &m);
		auto *cancel = new Fl_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
		cancel->callback(Modal::cancel_cb, &m);
		if (!m.run()) return std::nullopt;

		FormatChoice c;
		c.format.type = offered[static_cast<std::size_t>(std::max(0, type->value()))];
		c.format.label = name->value();
		c.format.wipe = wipe->value() != 0 && !c.format.type.empty();
		if (size) c.mib = std::clamp<std::uint64_t>(number(size), 1, max_mib);
		if (encrypt->value() && !c.format.type.empty()) {
			if (!*pass->value() || std::strcmp(pass->value(), again->value()) != 0) {
				edelib::alert("%s", _("The two passwords are empty or not the same."));
				continue;
			}
			c.format.passphrase = pass->value();
		}
		return c;
	}
}

std::optional<std::uint64_t> ask_size(const char *title, std::uint64_t mib, std::uint64_t min_mib,
                                      std::uint64_t max_mib) {
	const int w = 420, h = 3 * (LINE + 6) + BUTTON_H + 3 * PAD;
	Modal m(w, h, title);
	text_box(PAD, PAD, w - 2 * PAD, 2 * LINE,
	         format(_("Now: %llu MiB. Possible: from %llu to %llu MiB."), static_cast<unsigned long long>(mib),
	                static_cast<unsigned long long>(min_mib), static_cast<unsigned long long>(max_mib)));
	auto *size = new Fl_Int_Input(150, PAD + 2 * LINE + 6, w - 150 - PAD, LINE, _("New size (MiB):"));
	size->value(std::to_string(mib).c_str());
	size->take_focus();
	auto *ok = new Fl_Button(w - 2 * BUTTON_W - 2 * PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("&Continue"));
	ok->callback(Modal::accept_cb, &m);
	auto *cancel = new Fl_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	cancel->callback(Modal::cancel_cb, &m);
	if (!m.run()) return std::nullopt;
	return std::clamp(number(size), min_mib, max_mib);
}

std::optional<std::string> ask_table() {
	const int w = 420, h = 2 * (LINE + 6) + BUTTON_H + 3 * PAD;
	Modal m(w, h, _("New partition table"));
	auto *type = new Fl_Choice(150, PAD, w - 150 - PAD, LINE, _("Type:"));
	type->add(_("GPT (recommended)"));
	type->add(_("MBR (old computers)"));
	type->value(0);
	auto *ok = new Fl_Button(w - 2 * BUTTON_W - 2 * PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("&Continue"));
	ok->callback(Modal::accept_cb, &m);
	auto *cancel = new Fl_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	cancel->callback(Modal::cancel_cb, &m);
	if (!m.run()) return std::nullopt;
	return std::string(type->value() == 1 ? "dos" : "gpt");
}

namespace {

std::string selftest_text(const disks::Smart &s) {
	const std::string &w = s.selftest;
	if (w.empty()) return {};
	if (w == "inprogress")
		return s.selftest_percent >= 0 ? format(_("Self test running: %d%% left."), s.selftest_percent)
		                               : std::string(_("Self test running."));
	if (w == "success") return _("The last self test passed.");
	if (w == "aborted" || w == "interrupted") return _("The last self test was stopped.");
	return _("The last self test FAILED.");
}

// what the window shows; the answers of udisks arrive later, so they hold it weakly
struct Health {
	disks::Client &client;
	std::string drive;
	const std::function<const disks::Smart *()> &smart;
	Fl_Box *summary = nullptr;
	Fl_Hold_Browser *list = nullptr;
	Fl_Box *note = nullptr;

	void show(const std::vector<disks::Attribute> &rows) {
		const disks::Smart *s = smart();
		std::string text;
		if (!s) text = _("The drive is gone.");
		else {
			text = !s->known ? _("The drive has not been read yet.")
			       : s->failing ? _("THE DRIVE IS FAILING: copy your files elsewhere now.")
			                    : _("The drive reports no failure.");
			if (s->celsius > 0) text += " " + format(_("Temperature: %.0f °C."), s->celsius);
			if (s->hours > 0)
				text += " " + format(_("Powered on for %llu hours."), static_cast<unsigned long long>(s->hours));
			if (s->bad_sectors > 0)
				text += " " + format(_("Bad sectors: %lld."), static_cast<long long>(s->bad_sectors));
			text += " " + selftest_text(*s);
		}
		summary->copy_label(literal(text).c_str());
		list->clear();
		list->add((std::string(_("Attribute")) + "\t" + _("Value") + "\t" + _("Worst") + "\t" + _("Limit") + "\t" +
		           _("Raw")).c_str());
		for (const auto &a : rows)
			list->add((a.name + (a.failing ? " (!)" : "") + "\t" + a.value + "\t" + a.worst + "\t" + a.threshold +
			           "\t" + a.raw).c_str());
		list->window()->redraw();
	}
};

void load(const std::shared_ptr<Health> &h) {
	const disks::Smart *s = h->smart();
	if (!s) {
		h->show({});
		return;
	}
	std::weak_ptr<Health> weak = h;
	h->client.smart_attributes(h->drive, s->kind,
	                           [weak](std::optional<disks::Error>, const std::vector<disks::Attribute> &rows) {
		                           if (auto self = weak.lock()) self->show(rows);
	                           });
}

// asks the drive again, then shows what it said
void refresh(const std::shared_ptr<Health> &h) {
	const disks::Smart *s = h->smart();
	if (!s) return;
	std::weak_ptr<Health> weak = h;
	h->note->label(_("Reading the drive..."));
	h->client.smart_update(h->drive, s->kind, [weak](std::optional<disks::Error> error) {
		auto self = weak.lock();
		if (!self) return;
		self->note->copy_label(error ? literal(disks::printable(error->message)).c_str() : "");
		load(self);
	});
}

void test(const std::shared_ptr<Health> &h, const char *type) {
	const disks::Smart *s = h->smart();
	if (!s) return;
	std::weak_ptr<Health> weak = h;
	auto done = [weak](std::optional<disks::Error> error) {
		auto self = weak.lock();
		if (!self) return;
		self->note->copy_label(error ? literal(disks::printable(error->message)).c_str() : "");
		if (!error) refresh(self);
	};
	if (type) h->client.selftest(h->drive, s->kind, type, done);
	else h->client.selftest_abort(h->drive, s->kind, done);
}

}  // namespace

void show_health(disks::Client &client, const std::string &drive, const std::string &name,
                 const std::function<const disks::Smart *()> &smart) {
	const int w = 620, h = 440;
	Modal m(w, h, (std::string(_("Health")) + " - " + name).c_str());
	auto health = std::shared_ptr<Health>(new Health{client, drive, smart});
	health->summary = text_box(PAD, PAD, w - 2 * PAD, 3 * LINE, "");
	health->list = new Fl_Hold_Browser(PAD, PAD + 3 * LINE, w - 2 * PAD, h - 3 * LINE - LINE - BUTTON_H - 4 * PAD);
	static const int widths[] = {270, 60, 60, 60, 0};
	health->list->column_widths(widths);
	health->list->format_char(0);
	health->note = text_box(PAD, h - BUTTON_H - LINE - 2 * PAD, w - 2 * PAD, LINE, "");

	const int y = h - PAD - BUTTON_H, bw = 140;
	auto *quick = new Fl_Button(PAD, y, bw, BUTTON_H, _("&Short test"));
	auto *full = new Fl_Button(2 * PAD + bw, y, bw, BUTTON_H, _("&Full test"));
	auto *stop = new Fl_Button(3 * PAD + 2 * bw, y, bw, BUTTON_H, _("S&top test"));
	auto *close = new Fl_Button(w - PAD - BUTTON_W, y, BUTTON_W, BUTTON_H, _("&Close"));
	close->callback(Modal::cancel_cb, &m);
	std::shared_ptr<Health> *held = &health;
	quick->callback([](Fl_Widget *, void *p) { test(*static_cast<std::shared_ptr<Health> *>(p), "short"); }, held);
	full->callback([](Fl_Widget *, void *p) { test(*static_cast<std::shared_ptr<Health> *>(p), "extended"); }, held);
	stop->callback([](Fl_Widget *, void *p) { test(*static_cast<std::shared_ptr<Health> *>(p), nullptr); }, held);

	health->show({});
	load(health);
	refresh(health);
	m.run();
}

}  // namespace ui
