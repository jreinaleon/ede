// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "model.h"

#include <algorithm>
#include <filesystem>

#define UD "org.freedesktop.UDisks2."

namespace disks {

namespace {

const Properties *interface(const Objects &objects, const std::string &path, const char *name) {
	if (path.empty() || path[0] != '/') return nullptr;
	const auto object = objects.find(sdbus::ObjectPath{path});
	if (object == objects.end()) return nullptr;
	const auto it = object->second.find(name);
	return it == object->second.end() ? nullptr : &it->second;
}

// a property, or \p fallback when it is missing or of another type
template <typename T>
T get(const Properties *props, const char *name, T fallback = T{}) {
	if (!props) return fallback;
	const auto it = props->find(name);
	if (it == props->end() || !it->second.containsValueOfType<T>()) return fallback;
	return it->second.get<T>();
}

std::string object(const Properties *props, const char *name) {
	std::string p = get<sdbus::ObjectPath>(props, name);
	return p == "/" ? std::string() : p;
}

// udisks sends file names as byte arrays that end in a NUL
std::string bytes(const std::vector<std::uint8_t> &b) {
	std::string s(b.begin(), b.end());
	s.erase(std::min(s.find('\0'), s.size()));
	return s;
}

std::string trimmed(std::string s) {
	while (!s.empty() && s.back() == ' ') s.pop_back();
	s.erase(0, std::min(s.find_first_not_of(' '), s.size()));
	return s;
}

bool system_mount(const std::string &where) {
	for (const char *p : {"/", "/boot", "/boot/efi", "/efi", "/usr", "/var", "/etc", "/home"})
		if (where == p) return true;
	return where.starts_with("/boot/");
}

bool boot_config(const Properties *block) {
	using Config = std::vector<sdbus::Struct<std::string, std::map<std::string, sdbus::Variant>>>;
	for (const auto &entry : get<Config>(block, "Configuration")) {
		const std::string &kind = std::get<0>(entry);
		if (kind == "fstab" || kind == "crypttab") return true;
	}
	return false;
}

// what is written on a block device
void read_content(const Objects &objects, const std::string &path, const Held &held, Item &item) {
	const Properties *block = interface(objects, path, UD "Block");
	item.block = path;
	item.device = bytes(get<std::vector<std::uint8_t>>(block, "Device"));
	if (item.size == 0) item.size = get<std::uint64_t>(block, "Size");
	item.usage = get<std::string>(block, "IdUsage");
	item.type = get<std::string>(block, "IdType");
	item.version = get<std::string>(block, "IdVersion");
	item.label = printable(get<std::string>(block, "IdLabel"));
	item.uuid = get<std::string>(block, "IdUUID");
	item.read_only = get<bool>(block, "ReadOnly");
	item.boot_config = boot_config(block);

	const Properties *fs = interface(objects, path, UD "Filesystem");
	for (const auto &point : get<std::vector<std::vector<std::uint8_t>>>(fs, "MountPoints"))
		item.mounts.push_back(bytes(point));
	const Properties *swap = interface(objects, path, UD "Swapspace");
	item.swap = swap != nullptr;
	item.swap_active = get<bool>(swap, "Active");
	item.encrypted = interface(objects, path, UD "Encrypted") != nullptr;

	for (const auto &where : item.mounts)
		if (system_mount(where)) item.busy = Busy::System;
	if (item.busy == Busy::No && item.mounted()) item.busy = Busy::Mounted;
	if (item.busy == Busy::No && item.swap_active) item.busy = Busy::Swap;
	if (item.busy == Busy::No && held && held(item.device)) item.busy = Busy::Open;
}

// the block object of the unlocked device on top of \p path, or ""
std::string cleartext_of(const Objects &objects, const std::string &path) {
	for (const auto &[other, ifaces] : objects)
		if (object(interface(objects, other, UD "Block"), "CryptoBackingDevice") == path) return other;
	return {};
}

// a multi-device file system (btrfs) is mounted through one of its devices only
void mark_shared(std::vector<Disk> &disks) {
	std::vector<std::string> mounted;
	for (const auto &d : disks)
		for (const auto &i : d.items)
			if (i.mounted() && !i.uuid.empty()) mounted.push_back(i.uuid);
	for (auto &d : disks)
		for (auto &i : d.items)
			if (i.busy == Busy::No && !i.uuid.empty() &&
			    std::find(mounted.begin(), mounted.end(), i.uuid) != mounted.end())
				i.busy = Busy::Open;
}

// adds an item and, under it, the unlocked device of an encrypted one
void add(const Objects &objects, const Held &held, Disk &disk, Item item) {
	std::string clear;
	if (item.encrypted) clear = cleartext_of(objects, item.block);
	if (!clear.empty()) {
		item.unlocked = true;
		if (item.busy == Busy::No) item.busy = Busy::Open;
	}
	const int depth = item.depth;
	const std::size_t at = disk.items.size();
	disk.items.push_back(std::move(item));
	if (clear.empty()) return;

	Item inside;
	inside.depth = depth + 1;
	read_content(objects, clear, held, inside);
	// the encrypted partition is in use in the same way as what is inside it
	if (inside.busy == Busy::System || inside.busy == Busy::Mounted || inside.busy == Busy::Swap)
		disk.items[at].busy = inside.busy;
	add(objects, held, disk, std::move(inside));
}

std::uint64_t align_up(std::uint64_t v) { return (v + MiB - 1) / MiB * MiB; }
std::uint64_t align_down(std::uint64_t v) { return v / MiB * MiB; }

// the partitions of the table, with the holes between them
void read_partitions(const Objects &objects, const Held &held, Disk &disk) {
	std::vector<Item> parts;
	for (const auto &[path, ifaces] : objects) {
		const Properties *part = interface(objects, path, UD "Partition");
		if (!part || object(part, "Table") != disk.block) continue;
		Item item;
		item.kind = Kind::Partition;
		item.table = disk.block;
		item.offset = get<std::uint64_t>(part, "Offset");
		item.size = get<std::uint64_t>(part, "Size");
		item.part_name = printable(get<std::string>(part, "Name"));
		item.part_type = get<std::string>(part, "Type");
		item.number = get<std::uint32_t>(part, "Number");
		item.container = get<bool>(part, "IsContainer");
		item.logical = get<bool>(part, "IsContained");
		item.depth = item.logical ? 1 : 0;
		read_content(objects, path, held, item);
		parts.push_back(std::move(item));
	}
	std::sort(parts.begin(), parts.end(), [](const Item &a, const Item &b) { return a.offset < b.offset; });

	// the first MiB holds the table, and a GPT keeps a copy at the end
	const std::uint64_t end = disk.size > MiB && disk.table == "gpt" ? disk.size - MiB : disk.size;

	auto hole = [&](std::uint64_t from, std::uint64_t to, bool logical) {
		from = align_up(from);
		to = align_down(to);
		if (to <= from || to - from < MiB) return;
		Item item;
		item.kind = Kind::Free;
		item.table = disk.block;
		item.offset = from;
		item.size = to - from;
		item.logical = logical;
		item.depth = logical ? 1 : 0;
		item.read_only = disk.read_only;
		disk.items.push_back(std::move(item));
	};

	std::uint64_t cursor = MiB;
	for (std::size_t i = 0; i < parts.size(); i++) {
		const Item &p = parts[i];
		if (p.logical) continue;  // handled with its container
		hole(cursor, p.offset, false);
		cursor = std::max(cursor, p.offset + p.size);
		if (!p.container) {
			add(objects, held, disk, p);
			continue;
		}
		const std::uint64_t ext_end = p.offset + p.size;
		std::uint64_t inside = p.offset;
		disk.items.push_back(p);
		const std::size_t at = disk.items.size() - 1;
		for (const Item &l : parts) {
			if (!l.logical || l.offset < p.offset || l.offset >= ext_end) continue;
			// each logical partition has its own table in the MiB before it
			hole(inside + MiB, l.offset - std::min(l.offset, MiB), true);
			inside = std::max(inside, l.offset + l.size);
			if (l.busy != Busy::No) disk.items[at].busy = l.busy;
			add(objects, held, disk, l);
		}
		hole(inside + MiB, ext_end, true);
	}
	hole(cursor, end, false);
}

std::string drive_name(const Properties *drive) {
	return printable(trimmed(trimmed(get<std::string>(drive, "Vendor")) + " " + get<std::string>(drive, "Model")));
}

Smart read_smart(const Objects &objects, const std::string &drive) {
	Smart s;
	if (const Properties *ata = interface(objects, drive, UD "Drive.Ata")) {
		if (!get<bool>(ata, "SmartSupported") || !get<bool>(ata, "SmartEnabled")) return s;
		s.kind = SmartKind::Ata;
		s.known = get<std::uint64_t>(ata, "SmartUpdated") != 0;
		s.failing = get<bool>(ata, "SmartFailing");
		const double kelvin = get<double>(ata, "SmartTemperature");
		s.celsius = kelvin > 0 ? kelvin - 273.15 : 0;
		s.hours = get<std::uint64_t>(ata, "SmartPowerOnSeconds") / 3600;
		s.bad_sectors = get<std::int64_t>(ata, "SmartNumBadSectors", -1);
		s.selftest = get<std::string>(ata, "SmartSelftestStatus");
		s.selftest_percent = get<std::int32_t>(ata, "SmartSelftestPercentRemaining", -1);
	} else if (const Properties *nvme = interface(objects, drive, UD "NVMe.Controller")) {
		s.kind = SmartKind::Nvme;
		s.known = get<std::uint64_t>(nvme, "SmartUpdated") != 0;
		s.warnings = get<std::vector<std::string>>(nvme, "SmartCriticalWarning");
		s.failing = !s.warnings.empty();
		const std::uint16_t kelvin = get<std::uint16_t>(nvme, "SmartTemperature");
		s.celsius = kelvin > 0 ? kelvin - 273.15 : 0;
		s.hours = get<std::uint64_t>(nvme, "SmartPowerOnHours");
		s.selftest = get<std::string>(nvme, "SmartSelftestStatus");
		s.selftest_percent = get<std::int32_t>(nvme, "SmartSelftestPercentRemaining", -1);
	}
	return s;
}

void read_block(const Objects &objects, const Held &held, Disk &disk) {
	const Properties *block = interface(objects, disk.block, UD "Block");
	disk.device = bytes(get<std::vector<std::uint8_t>>(block, "Device"));
	disk.size = get<std::uint64_t>(block, "Size");
	disk.read_only = get<bool>(block, "ReadOnly");
	if (disk.size == 0) {
		disk.no_medium = true;
		return;
	}
	if (const Properties *table = interface(objects, disk.block, UD "PartitionTable")) {
		disk.table = get<std::string>(table, "Type");
		read_partitions(objects, held, disk);
		return;
	}
	Item item;
	read_content(objects, disk.block, held, item);
	add(objects, held, disk, std::move(item));
}

}  // namespace

bool held_in_sysfs(const std::string &device) {
	const std::string name = device.substr(device.find_last_of('/') + 1);
	if (name.empty()) return false;
	std::error_code error;
	const std::filesystem::directory_iterator holders("/sys/class/block/" + name + "/holders", error);
	return !error && holders != std::filesystem::directory_iterator();
}

bool Disk::idle() const {
	return std::all_of(items.begin(), items.end(), [](const Item &i) { return i.busy == Busy::No; });
}

std::vector<Disk> read_disks(const Objects &objects, const Held &held) {
	std::vector<Disk> out;
	std::vector<std::string> with_block;  // drives that have their whole-device block

	for (const auto &[path, ifaces] : objects) {
		const Properties *block = interface(objects, path, UD "Block");
		if (!block || interface(objects, path, UD "Partition")) continue;
		if (get<bool>(block, "HintIgnore") || !object(block, "CryptoBackingDevice").empty()) continue;

		Disk disk;
		disk.block = path;
		disk.drive = object(block, "Drive");
		const Properties *drive = interface(objects, disk.drive, UD "Drive");
		const Properties *loop = interface(objects, path, UD "Loop");
		const std::string device = bytes(get<std::vector<std::uint8_t>>(block, "Device"));
		// unused loop devices and memory disks are not disks of the user
		if (!drive && get<std::uint64_t>(block, "Size") == 0) continue;
		if (device.starts_with("/dev/ram") || device.starts_with("/dev/zram")) continue;
		// the second path to the same drive (multipath) is shown once
		if (drive && std::find(with_block.begin(), with_block.end(), disk.drive) != with_block.end()) continue;

		if (drive) {
			with_block.push_back(disk.drive);
			disk.name = drive_name(drive);
			disk.serial = printable(get<std::string>(drive, "Serial"));
			disk.bus = get<std::string>(drive, "ConnectionBus");
			disk.removable = get<bool>(drive, "Removable") || get<bool>(drive, "MediaRemovable") ||
			                 disk.bus == "usb" || disk.bus == "sdio";
			disk.ejectable = get<bool>(drive, "Ejectable");
			disk.optical = get<bool>(drive, "Optical");
			disk.can_power_off = get<bool>(drive, "CanPowerOff") && !disk.optical;
			disk.smart = read_smart(objects, disk.drive);
		}
		if (loop) disk.backing_file = printable(bytes(get<std::vector<std::uint8_t>>(loop, "BackingFile")));
		read_block(objects, held, disk);
		out.push_back(std::move(disk));
	}

	mark_shared(out);
	std::sort(out.begin(), out.end(), [](const Disk &a, const Disk &b) { return a.device < b.device; });
	return out;
}

std::vector<Job> read_jobs(const Objects &objects) {
	std::vector<Job> out;
	for (const auto &[path, ifaces] : objects) {
		const Properties *job = interface(objects, path, UD "Job");
		if (!job) continue;
		Job j;
		j.path = path;
		j.operation = get<std::string>(job, "Operation");
		for (const auto &o : get<std::vector<sdbus::ObjectPath>>(job, "Objects")) j.objects.push_back(o);
		if (get<bool>(job, "ProgressValid")) j.progress = std::clamp(get<double>(job, "Progress"), 0.0, 1.0);
		j.cancelable = get<bool>(job, "Cancelable");
		out.push_back(std::move(j));
	}
	return out;
}

Allowed allowed(const Disk &disk, const Item &item) {
	Allowed a;
	const bool writable = !disk.read_only && !item.read_only && !disk.no_medium;
	const bool idle = item.busy == Busy::No;

	if (item.kind == Kind::Free) {
		a.create = writable;
		return a;
	}
	if (item.container) {
		// deleting it takes its logical partitions with it: they go first, one by one
		const bool empty = std::none_of(disk.items.begin(), disk.items.end(), [&](const Item &i) {
			return i.kind == Kind::Partition && i.logical;
		});
		a.erase = writable && idle && empty;
		return a;
	}

	a.mount = item.filesystem() && !item.mounted();
	a.unmount = item.mounted() && item.busy != Busy::System;
	a.unlock = item.encrypted && !item.unlocked;
	a.lock = item.encrypted && item.unlocked && item.busy != Busy::System && item.busy != Busy::Mounted &&
	         item.busy != Busy::Swap;
	a.swap_on = item.swap && !item.swap_active && idle;
	a.swap_off = item.swap_active;

	if (!writable || !idle) return a;
	// an unlocked device can be formatted, but it is not a partition of its own
	a.format = true;
	a.erase = item.kind == Kind::Partition;
	a.label = item.filesystem();
	a.check = a.repair = item.filesystem();
	const bool sized = item.kind == Kind::Partition && item.filesystem();
	a.shrink = sized;
	a.grow = sized && max_size(disk, item) > item.size;
	return a;
}

std::uint64_t max_size(const Disk &disk, const Item &item) {
	if (item.kind != Kind::Partition) return item.size;
	std::uint64_t end = item.offset + item.size;
	for (const Item &hole : disk.items) {
		if (hole.kind != Kind::Free || hole.logical != item.logical) continue;
		// a hole that starts where the partition ends, but for the alignment
		if (hole.offset >= end && hole.offset - end <= (item.logical ? 2 * MiB : MiB))
			return align_down(hole.offset + hole.size - item.offset);
	}
	return item.size;
}

bool same_target(const Item &shown, const Item &item) {
	return shown.kind == item.kind && shown.block == item.block && shown.table == item.table &&
	       shown.offset == item.offset && shown.size == item.size && shown.uuid == item.uuid &&
	       shown.type == item.type && shown.label == item.label;
}

bool same_target(const Disk &shown, const Disk &disk) {
	return shown.block == disk.block && shown.drive == disk.drive && shown.size == disk.size &&
	       shown.serial == disk.serial && shown.backing_file == disk.backing_file && shown.table == disk.table;
}

const Item *find_item(const Disk &disk, const Item &item) {
	for (const Item &i : disk.items)
		if (item.kind == Kind::Free ? i.kind == Kind::Free && i.offset == item.offset : i.block == item.block)
			return &i;
	return nullptr;
}

std::string printable(const std::string &text) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		const unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 && c >= 0xc2 ? 2 : (c & 0xf0) == 0xe0 ? 3 :
		                (c & 0xf8) == 0xf0 && c <= 0xf4 ? 4 : 0;
		for (std::size_t k = 1; n && k < n; k++)
			if (i + k >= text.size() || (static_cast<unsigned char>(text[i + k]) & 0xc0) != 0x80) n = 0;
		if (n == 0) {
			out += '?';
			i++;
			continue;
		}
		if (n == 1 && (c < 0x20 || c == 0x7f)) out += ' ';
		else out.append(text, i, n);
		i += n;
	}
	return out;
}

}  // namespace disks
