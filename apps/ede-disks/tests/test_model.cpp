// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The disks read from udisks2's objects, and what is allowed on them.

#include "model.h"

#include <cstdio>
#include <cstdlib>

using namespace disks;

namespace {

#define CHECK(x)                                                       \
	do {                                                               \
		if (!(x)) {                                                    \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); \
			std::exit(1);                                              \
		}                                                              \
	} while (0)

const std::string UD = "org.freedesktop.UDisks2.";
const std::string B = "/org/freedesktop/UDisks2/block_devices/";
const std::string D = "/org/freedesktop/UDisks2/drives/";
using Bytes = std::vector<std::uint8_t>;

Objects objects;

template <typename T>
void set(const std::string &path, const std::string &iface, const std::string &name, const T &value) {
	objects[sdbus::ObjectPath{path}][UD + iface][name] = sdbus::Variant{value};
}

Bytes bytes(const std::string &s) {
	Bytes b(s.begin(), s.end());
	b.push_back(0);
	return b;
}

void block(const std::string &name, std::uint64_t size, const std::string &drive = "",
           const std::string &usage = "", const std::string &type = "", const std::string &label = "") {
	set(B + name, "Block", "Device", bytes("/dev/" + name));
	set(B + name, "Block", "Size", size);
	set(B + name, "Block", "Drive", sdbus::ObjectPath{drive.empty() ? "/" : D + drive});
	set(B + name, "Block", "CryptoBackingDevice", sdbus::ObjectPath{"/"});
	set(B + name, "Block", "IdUsage", usage);
	set(B + name, "Block", "IdType", type);
	set(B + name, "Block", "IdLabel", label);
	set(B + name, "Block", "IdUUID", usage.empty() ? std::string() : "uuid-" + name);
}

void partition(const std::string &name, const std::string &table, std::uint64_t offset, std::uint64_t size,
               bool container = false, bool logical = false) {
	set(B + name, "Partition", "Table", sdbus::ObjectPath{B + table});
	set(B + name, "Partition", "Offset", offset);
	set(B + name, "Partition", "Size", size);
	set(B + name, "Partition", "IsContainer", container);
	set(B + name, "Partition", "IsContained", logical);
}

void filesystem(const std::string &name, const std::vector<Bytes> &mounts = {}) {
	set(B + name, "Filesystem", "MountPoints", mounts);
}

bool nothing_held(const std::string &) { return false; }

const Disk *disk(const std::vector<Disk> &all, const std::string &device) {
	for (const auto &d : all)
		if (d.device == "/dev/" + device) return &d;
	return nullptr;
}

const Item *item(const Disk &d, const std::string &device) {
	for (const auto &i : d.items)
		if (i.device == "/dev/" + device) return &i;
	return nullptr;
}

}  // namespace

int main() {
	const std::uint64_t G = 1024 * MiB;

	// the system disk: GPT with /boot/efi, /, swap and free space at the end
	set(D + "sata", "Drive", "Vendor", std::string("ATA"));
	set(D + "sata", "Drive", "Model", std::string("System Disk"));
	set(D + "sata", "Drive.Ata", "SmartSupported", true);
	set(D + "sata", "Drive.Ata", "SmartEnabled", true);
	set(D + "sata", "Drive.Ata", "SmartUpdated", std::uint64_t(100));
	set(D + "sata", "Drive.Ata", "SmartTemperature", 303.15);
	set(D + "sata", "Drive.Ata", "SmartPowerOnSeconds", std::uint64_t(7200));
	block("sda", 100 * G, "sata");
	set(B + "sda", "PartitionTable", "Type", std::string("gpt"));
	block("sda1", G, "sata", "filesystem", "vfat");
	partition("sda1", "sda", MiB, G);
	filesystem("sda1", {bytes("/boot/efi")});
	block("sda2", 50 * G, "sata", "filesystem", "ext4", "root\n\x01");
	partition("sda2", "sda", MiB + G, 50 * G);
	filesystem("sda2", {bytes("/")});
	block("sda3", 4 * G, "sata", "other", "swap");
	partition("sda3", "sda", MiB + 51 * G, 4 * G);
	set(B + "sda3", "Swapspace", "Active", true);

	// a USB stick with one unmounted ext4, listed in fstab, and room after it
	set(D + "usb", "Drive", "ConnectionBus", std::string("usb"));
	set(D + "usb", "Drive", "CanPowerOff", true);
	block("sdb", 16 * G, "usb");
	set(B + "sdb", "PartitionTable", "Type", std::string("dos"));
	block("sdb1", 2 * G, "usb", "filesystem", "ext4", "DATA");
	partition("sdb1", "sdb", MiB, 2 * G);
	filesystem("sdb1");
	using Config = std::vector<sdbus::Struct<std::string, std::map<std::string, sdbus::Variant>>>;
	set(B + "sdb1", "Block", "Configuration", Config{{std::string("fstab"), {}}});
	// an extended partition with one logical one
	block("sdb2", 8 * G, "usb");
	partition("sdb2", "sdb", MiB + 4 * G, 8 * G, true);
	block("sdb5", G, "usb", "filesystem", "vfat", "LOGICAL");
	partition("sdb5", "sdb", 4 * G + 2 * MiB, G, false, true);
	filesystem("sdb5");

	// an unlocked encrypted disk whose inside is mounted, an empty card reader, loops
	block("sdc", 8 * G, "crypt", "crypto", "crypto_LUKS");
	set(B + "sdc", "Encrypted", "HintEncryptionType", std::string("luks2"));
	block("dm-0", 8 * G - 16 * MiB, "", "filesystem", "ext4", "INSIDE");
	set(B + "dm-0", "Block", "CryptoBackingDevice", sdbus::ObjectPath{B + "sdc"});
	filesystem("dm-0", {bytes("/media/user/INSIDE")});
	set(D + "crypt", "Drive", "Model", std::string("Box"));
	block("sdd", 0, "reader");
	set(D + "reader", "Drive", "MediaRemovable", true);
	block("loop0", 0);
	block("zram0", G);
	// an array member with something on top of it
	block("sde", G, "member", "raid", "linux_raid_member");
	set(D + "member", "Drive", "Model", std::string("Member"));

	const Held held = [](const std::string &device) { return device == "/dev/sde"; };
	const auto all = read_disks(objects, held);

	CHECK(all.size() == 5);
	const Disk *sda = disk(all, "sda");
	CHECK(sda && sda->name == "ATA System Disk" && sda->table == "gpt" && !sda->idle() && !sda->removable);
	CHECK(sda->smart.kind == SmartKind::Ata && sda->smart.known && sda->smart.hours == 2);
	CHECK(sda->smart.celsius > 29.9 && sda->smart.celsius < 30.1);
	CHECK(sda->items.size() == 4);
	CHECK(item(*sda, "sda1")->busy == Busy::System && item(*sda, "sda2")->busy == Busy::System);
	CHECK(item(*sda, "sda2")->label == "root  ");
	CHECK(item(*sda, "sda3")->busy == Busy::Swap && allowed(*sda, *item(*sda, "sda3")).swap_off);
	for (const char *name : {"sda1", "sda2", "sda3"}) {
		const Allowed a = allowed(*sda, *item(*sda, name));
		CHECK(!a.format && !a.erase && !a.grow && !a.shrink && !a.unmount && !a.check);
	}
	// free space on the system disk can be used; the GPT's copy at the end is left alone
	const Item &hole = sda->items.back();
	CHECK(hole.kind == Kind::Free && hole.offset == MiB + 55 * G && hole.offset + hole.size == 100 * G - MiB);
	CHECK(allowed(*sda, hole).create);

	const Disk *sdb = disk(all, "sdb");
	CHECK(sdb && sdb->removable && sdb->can_power_off && sdb->idle() && sdb->table == "dos");
	const Item *data = item(*sdb, "sdb1");
	CHECK(data && data->boot_config);
	const Allowed a = allowed(*sdb, *data);
	CHECK(a.mount && a.format && a.erase && a.grow && a.shrink && a.label && a.check && !a.unmount);
	CHECK(max_size(*sdb, *data) == 4 * G);  // up to the extended partition
	// an extended partition with something in it is not deleted
	CHECK(!allowed(*sdb, *item(*sdb, "sdb2")).erase && !allowed(*sdb, *item(*sdb, "sdb2")).format);
	CHECK(item(*sdb, "sdb5")->depth == 1 && item(*sdb, "sdb5")->logical);
	int holes = 0;
	for (const auto &i : sdb->items)
		if (i.kind == Kind::Free) {
			holes++;
			CHECK(i.offset % MiB == 0 && i.size >= MiB && i.offset + i.size <= 16 * G);
			if (i.logical) CHECK(i.offset > 4 * G && i.offset + i.size == MiB + 12 * G);
		}
	CHECK(holes == 3);

	const Disk *sdc = disk(all, "sdc");
	CHECK(sdc && sdc->items.size() == 2 && !sdc->idle());
	CHECK(sdc->items[0].unlocked && sdc->items[0].busy == Busy::Mounted && sdc->items[1].depth == 1);
	CHECK(!allowed(*sdc, sdc->items[0]).format && !allowed(*sdc, sdc->items[0]).lock);
	CHECK(allowed(*sdc, sdc->items[1]).unmount && !allowed(*sdc, sdc->items[1]).format);

	const Disk *sdd = disk(all, "sdd");
	CHECK(sdd && sdd->no_medium && sdd->items.empty());

	const Disk *sde = disk(all, "sde");
	CHECK(sde && sde->items.size() == 1 && sde->items[0].busy == Busy::Open && !sde->idle());
	CHECK(!allowed(*sde, sde->items[0]).format);

	// the confirmation is for what was shown, not for what took its place
	Item other = *data;
	CHECK(same_target(*data, other));
	other.uuid = "another";
	CHECK(!same_target(*data, other));
	Disk swapped = *sdb;
	swapped.serial = "another stick";
	CHECK(!same_target(*sdb, swapped));
	CHECK(find_item(*sdb, *data) == data);

	// read only media: nothing is written
	set(B + "sdb", "Block", "ReadOnly", true);
	const auto locked = read_disks(objects, nothing_held);
	const Disk *ro = disk(locked, "sdb");
	CHECK(!allowed(*ro, *item(*ro, "sdb1")).format && allowed(*ro, *item(*ro, "sdb1")).mount);

	// text from a device
	CHECK(printable("a\xff\xc3\xb1\tz") == "a?\xc3\xb1 z");

	// before the library's own statics go
	objects.clear();

	std::puts("ok");
}
