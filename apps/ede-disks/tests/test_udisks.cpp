// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The operations of ede-disks against a real udisks2, on a loop device over a file of its
// own. It writes only there. Needs root, udisks2 running and loop devices; skipped (77)
// otherwise, and unless EDE_DISKS_TEST_REAL is set.

#include "model.h"
#include "ops.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>

using namespace disks;

namespace {

std::unique_ptr<sdbus::IConnection> bus;
std::unique_ptr<Client> client;
std::string loop;  // /dev/loopN

#define CHECK(x)                                                              \
	do {                                                                      \
		if (!(x)) {                                                           \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x);        \
			finish(1);                                                        \
		}                                                                     \
	} while (0)

[[noreturn]] void finish(int code) {
	if (!loop.empty()) {
		const std::string cmd = "umount " + loop + "p* 2>/dev/null; losetup -d " + loop;
		if (std::system(cmd.c_str()) != 0) std::printf("could not detach %s\n", loop.c_str());
	}
	std::remove("ede-disks-test.img");
	std::exit(code);
}

void wait_for(const bool &ready) {
	const auto end = std::chrono::steady_clock::now() + std::chrono::minutes(3);
	while (!ready && std::chrono::steady_clock::now() < end)
		if (!bus->processPendingEvent()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	CHECK(ready);
}

// runs one operation and says whether udisks did it
bool run(const std::function<void(Done)> &operation, bool expected = true) {
	bool ready = false;
	bool failed = false;
	std::string said;
	operation([&](const std::optional<Error> &e) {
		if (e) {
			failed = true;
			said = e->name + ": " + e->message;
		}
		ready = true;
	});
	wait_for(ready);
	if (failed && expected) std::printf("  %s\n", said.c_str());
	return !failed;
}

Disk disk() {
	std::this_thread::sleep_for(std::chrono::milliseconds(500));
	if (std::system("udevadm settle") != 0) std::printf("udevadm settle failed\n");
	bool ready = false;
	Disk found;
	client->objects([&](const std::optional<Error> &error, const Objects &objects) {
		CHECK(!error);
		for (auto &d : read_disks(objects))
			if (d.device == loop) found = d;
		ready = true;
	});
	wait_for(ready);
	return found;
}

const Item *first(const Disk &d, Kind kind) {
	for (const Item &i : d.items)
		if (i.kind == kind && i.depth == 0) return &i;
	return nullptr;
}

}  // namespace

int main() {
	if (!std::getenv("EDE_DISKS_TEST_REAL") || geteuid() != 0) return 77;
	{
		std::ofstream img("ede-disks-test.img");
	}
	std::filesystem::resize_file("ede-disks-test.img", 2048 * MiB);
	FILE *p = popen("losetup -fP --show ede-disks-test.img", "r");
	char line[64] = "";
	if (!p || !std::fgets(line, sizeof(line), p)) return 77;
	pclose(p);
	loop = line;
	loop.erase(loop.find_last_not_of('\n') + 1);

	bus = sdbus::createSystemBusConnection();
	client = std::make_unique<Client>(*bus, [](double seconds, std::function<void()> then) {
		std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
		then();
	});

	std::vector<Filesystem> types;
	bool ready = false;
	client->filesystems([&](const std::vector<Filesystem> &list) { types = list; ready = true; });
	wait_for(ready);
	for (const auto &t : types)
		std::printf("%-6s format %d check %d repair %d grow %d shrink %d\n", t.type.c_str(), t.format, t.check,
		            t.repair, t.grow, t.shrink);

	Disk d = disk();
	CHECK(!d.block.empty());
	const std::string whole = d.block;

	// a GPT, a partition with ext4, mount and unmount
	CHECK(run([&](Done done) { client->new_table(whole, "gpt", done); }));
	d = disk();
	CHECK(d.table == "gpt" && d.items.size() == 1 && d.items[0].kind == Kind::Free);
	CHECK(run([&](Done done) {
		client->create_partition(whole, d.items[0].offset, 500 * MiB, false, false, {"ext4", "FIRST"}, done);
	}));
	d = disk();
	const Item *part = first(d, Kind::Partition);
	CHECK(part && part->type == "ext4" && part->label == "FIRST" && part->size == 500 * MiB);
	std::string block = part->block;
	CHECK(run([&](Done done) { client->mount(block, done); }));
	d = disk();
	part = first(d, Kind::Partition);
	CHECK(part->mounted() && part->busy == Busy::Mounted && !allowed(d, *part).erase && !allowed(d, *part).format);
	CHECK(!d.idle());
	CHECK(run([&](Done done) { client->unmount(block, done); }));
	d = disk();
	part = first(d, Kind::Partition);
	CHECK(allowed(d, *part).erase && allowed(d, *part).grow && max_size(d, *part) > 1900 * MiB);
	CHECK(run([&](Done done) { client->set_label(block, "OTHER", done); }));
	// used since it was made, as any real file system
	CHECK(run([&](Done done) { client->mount(block, done); }));
	CHECK(run([&](Done done) { client->unmount(block, done); }));
	CHECK(first(disk(), Kind::Partition)->label == "OTHER");

	// grow and shrink the file system with its partition
	CHECK(run([&](Done done) { client->resize(block, "ext4", 500 * MiB, 900 * MiB, done); }));
	d = disk();
	CHECK(first(d, Kind::Partition)->size == 900 * MiB);
	CHECK(run([&](Done done) { client->resize(block, "ext4", 900 * MiB, 300 * MiB, done); }));
	d = disk();
	CHECK(first(d, Kind::Partition)->size == 300 * MiB);
	bool clean = false;
	ready = false;
	client->check(block, [&](const std::optional<Error> &e, bool c) { clean = !e && c; ready = true; });
	wait_for(ready);
	CHECK(clean);

	// the same with NTFS, when its tools are there
	for (const auto &t : types) {
		if (t.type != "ntfs" || !t.format || !t.grow || !t.shrink) continue;
		CHECK(run([&](Done done) { client->format(block, {"ntfs", "WIN"}, done); }));
		CHECK(run([&](Done done) { client->resize(block, "ntfs", 300 * MiB, 600 * MiB, done); }));
		// ntfsresize leaves it marked for a check until Windows, or the repair, clears it
		bool repaired = false;
		client->repair(block, [&](const std::optional<Error> &e, bool) { CHECK(!e); repaired = true; });
		wait_for(repaired);
		CHECK(run([&](Done done) { client->resize(block, "ntfs", 600 * MiB, 200 * MiB, done); }));
		CHECK(first(disk(), Kind::Partition)->size == 200 * MiB);
	}

	// encrypted: format, unlock shows what is inside, lock
	if (std::filesystem::exists("/sys/module/dm_crypt")) {
		CHECK(run([&](Done done) { client->format(block, {"ext4", "SECRET", "a pass phrase"}, done); }));
		d = disk();
		part = first(d, Kind::Partition);
		CHECK(part->encrypted);
		if (part->unlocked) CHECK(run([&](Done done) { client->lock(block, done); }));
		d = disk();
		CHECK(allowed(d, *first(d, Kind::Partition)).unlock);
		CHECK(!run([&](Done done) { client->unlock(block, "wrong", done); }, false));
		CHECK(run([&](Done done) { client->unlock(block, "a pass phrase", done); }));
		d = disk();
		part = first(d, Kind::Partition);
		CHECK(part->unlocked && part->busy == Busy::Open && !allowed(d, *part).erase && allowed(d, *part).lock);
		CHECK(d.items.size() >= 2 && d.items[1].depth == 1 && d.items[1].label == "SECRET");
		CHECK(run([&](Done done) { client->lock(block, done); }));
	} else
		std::puts("no dm-crypt in this kernel: encryption not tested");

	// swap
	CHECK(run([&](Done done) { client->format(block, {"swap", "SW"}, done); }));
	CHECK(first(disk(), Kind::Partition)->swap);

	// delete, then a file system on the whole device
	CHECK(run([&](Done done) { client->delete_partition(block, done); }));
	d = disk();
	CHECK(d.items.size() == 1 && d.items[0].kind == Kind::Free);

	// MBR: a partition and no more than the table takes
	CHECK(run([&](Done done) { client->new_table(whole, "dos", done); }));
	d = disk();
	CHECK(d.table == "dos");
	CHECK(run([&](Done done) {
		client->create_partition(whole, d.items[0].offset, 100 * MiB, false, true, {"vfat", "DOS"}, done);
	}));
	d = disk();
	CHECK(first(d, Kind::Partition) && first(d, Kind::Partition)->type == "vfat" && first(d, Kind::Free));
	// a partition without file system
	CHECK(run([&](Done done) {
		client->create_partition(whole, first(d, Kind::Free)->offset, 50 * MiB, false, true, {}, done);
	}));
	d = disk();
	CHECK(d.items.size() == 3 && d.items[1].kind == Kind::Partition && d.items[1].usage.empty());

	std::puts("ok");
	finish(0);
}
