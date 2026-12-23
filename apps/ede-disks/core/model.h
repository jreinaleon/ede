// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What udisks2 knows about disks, as ede-disks shows it, and what may be done with each part.
// No D-Bus calls and no user texts here: it reads the objects it is given (tested by itself).

#ifndef EDE_DISKS_MODEL_H
#define EDE_DISKS_MODEL_H

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace disks {

// the reply of GetManagedObjects
using Properties = std::map<std::string, sdbus::Variant>;
using Interfaces = std::map<std::string, Properties>;
using Objects = std::map<sdbus::ObjectPath, Interfaces>;

constexpr std::uint64_t MiB = 1024 * 1024;

// a partition, a hole in the partition table, or what is written straight on a device
enum class Kind { Partition, Free, Device };

// why something must not be erased, deleted or resized
enum class Busy { No, Mounted, System, Swap, Open };

struct Item {
	Kind kind = Kind::Device;
	std::string block;      // block object; empty for a hole
	std::string table;      // object of the partition table it is in (partitions and holes)
	std::string device;     // /dev/...
	std::uint64_t offset = 0, size = 0;
	std::string usage;      // udisks' IdUsage: filesystem, crypto, raid, other, ""
	std::string type;       // ext4, vfat, crypto_LUKS, swap...
	std::string version, label, uuid, part_name, part_type;
	unsigned number = 0;    // of the partition
	std::vector<std::string> mounts;
	bool encrypted = false;  // a locked or unlocked LUKS device
	bool unlocked = false;
	bool swap = false;       // swap space
	bool swap_active = false;
	bool container = false;  // extended partition
	bool logical = false;    // inside an extended partition
	bool read_only = false;
	bool boot_config = false;  // listed in fstab or crypttab
	int depth = 0;           // 1: inside an encrypted or extended partition
	Busy busy = Busy::No;

	bool filesystem() const { return usage == "filesystem"; }
	bool mounted() const { return !mounts.empty(); }
};

enum class SmartKind { None, Ata, Nvme };

struct Smart {
	SmartKind kind = SmartKind::None;
	bool known = false;       // read at least once
	bool failing = false;
	double celsius = 0;       // 0: unknown
	std::uint64_t hours = 0;  // powered on
	std::int64_t bad_sectors = -1;
	std::string selftest;     // udisks' status word
	int selftest_percent = -1;  // still to do
	std::vector<std::string> warnings;  // NVMe critical warnings
};

struct Disk {
	std::string drive;   // drive object, or empty (loop device, RAID, logical volume)
	std::string block;   // whole-device block object, or empty (no medium)
	std::string device;  // /dev/...
	std::string name, serial, bus, backing_file;
	std::string table;   // "gpt", "dos" or "" without a partition table
	std::uint64_t size = 0;
	bool removable = false, ejectable = false, can_power_off = false, optical = false;
	bool read_only = false, no_medium = false;
	Smart smart;
	std::vector<Item> items;  // in disk order; holes included

	// true when nothing on the disk is in use, so it can be given a new table or formatted
	bool idle() const;
};

struct Job {
	std::string path, operation;
	std::vector<std::string> objects;
	double progress = -1;  // 0..1, or -1 when unknown
	bool cancelable = false;
};

// whether the kernel has something on top of a block device (LUKS, LVM, RAID) open
using Held = std::function<bool(const std::string &device)>;
bool held_in_sysfs(const std::string &device);

std::vector<Disk> read_disks(const Objects &objects, const Held &held = held_in_sysfs);
std::vector<Job> read_jobs(const Objects &objects);

struct Allowed {
	bool mount = false, unmount = false, unlock = false, lock = false;
	bool swap_on = false, swap_off = false;
	bool format = false, erase = false;  // erase: delete the partition
	bool create = false;                 // a partition in a hole
	bool grow = false, shrink = false;   // the file system type has to allow it too
	bool label = false, check = false, repair = false;
};

Allowed allowed(const Disk &disk, const Item &item);

// the largest size the partition can have without moving: up to what follows it
std::uint64_t max_size(const Disk &disk, const Item &item);

// false if what is at \p item now is not what the user was shown
bool same_target(const Item &shown, const Item &item);
bool same_target(const Disk &shown, const Disk &disk);

// an item by its block object, or a hole by its place; nullptr if it is gone
const Item *find_item(const Disk &disk, const Item &item);

// text from a device (labels, models) as one safe line of UTF-8
std::string printable(const std::string &text);

}  // namespace disks
#endif
