// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#undef NDEBUG
#include "info.h"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace sysinfo;

namespace {

void write(const std::string &path, const std::string &text) {
	std::filesystem::create_directories(std::filesystem::path(path).parent_path());
	std::ofstream(path) << text;
}

void texts() {
	assert(printable(" a\tb\n") == "a b");
	assert(printable("\xc3\xb1 \xff \xc0\xaf \xed\xa0\x80") == "\xc3\xb1 ? ?? ???");

	auto os = parse_os_release("# c\nNAME=Debian\nPRETTY_NAME=\"Debian \\\"sid\\\"\"\nX='a b'\nbroken\n");
	assert(os["NAME"] == "Debian" && os["PRETTY_NAME"] == "Debian \"sid\"" && os["X"] == "a b" && os.size() == 3);

	const Cpu cpu = parse_cpuinfo(
	    "processor\t: 0\nmodel name\t: Fast CPU\nphysical id\t: 0\ncore id\t\t: 0\nflags\t\t: fpu hypervisor\n\n"
	    "processor\t: 1\nmodel name\t: Fast CPU\nphysical id\t: 0\ncore id\t\t: 0\n\n"
	    "processor\t: 2\nphysical id\t: 1\ncore id\t\t: 0\n");
	assert(cpu.model == "Fast CPU" && cpu.threads == 3 && cpu.cores == 2 && cpu.virtual_machine);
	assert(parse_cpuinfo("processor : 0\nflags : fpu\n").cores == 0);
	assert(!parse_cpuinfo("flags : nohypervisor\n").virtual_machine);

	auto memory = parse_meminfo("MemTotal:  2048 kB\nSwapTotal: 0 kB\n");
	assert(memory["MemTotal"] == 2048 * 1024 && memory["SwapTotal"] == 0);
	assert(parse_number("3600.55 12.0\n") == 3600 && parse_number("x") == 0);
}

void lists() {
	const auto pci = parse_lspci(
	    "Slot:\t00:02.0\nClass:\tVGA compatible controller [0300]\nVendor:\tIntel Corporation [8086]\n"
	    "Device:\tUHD Graphics 620 [5917]\nDriver:\ti915\nModule:\ti915\n\n"
	    "Slot:\t00:1f.3\nClass:\tAudio device [0403]\nVendor:\tIntel Corporation [8086]\n"
	    "Device:\tHD Audio [rev] [9d71]\n");
	assert(pci.size() == 2);
	assert(pci[0].graphics && pci[0].driver == "i915" && pci[0].name == "UHD Graphics 620");
	assert(pci[0].kind == "VGA compatible controller" && pci[0].vendor == "Intel Corporation");
	assert(!pci[1].graphics && pci[1].driver.empty() && pci[1].name == "HD Audio [rev]");

	const auto usb = parse_lsusb("Bus 001 Device 001: ID 1d6b:0002 Linux Foundation 2.0 root hub\n"
	                             "Bus 001 Device 002: ID 046d:c077 Logitech, Inc. M105 Mouse\n"
	                             "Bus 001 Device 003: ID dead:beef\nnoise\n");
	assert(usb.size() == 2 && usb[0].id == "046d:c077" && usb[0].name == "Logitech, Inc. M105 Mouse");
	assert(usb[1].id == "dead:beef" && usb[1].name.empty());

	const auto mounts = parse_mounts("sysfs /sys sysfs rw 0 0\n/dev/sda1 / ext4 rw 0 0\n"
	                                 "/dev/sda1 /again ext4 rw 0 0\n/dev/sdb1 /media/My\\040Disk vfat rw 0 0\n"
	                                 "/dev/loop0 /snap/x squashfs ro 0 0\nserver:/x /net nfs rw 0 0\n");
	assert(mounts.size() == 2 && mounts[0].point == "/" && mounts[1].point == "/media/My Disk");
	assert(usage("/") && usage("/")->total >= usage("/")->used);
	assert(!usage("/no/such/place"));

	const std::string text = report({{"A", "", true, false}, {"b", "1", false, false}, {"c", "2", false, true},
	                                 {"B", "", true, false}, {"d", "3", false, false}});
	assert(text == "A\nb: 1\n\nB\nd: 3\n");
}

void disks() {
	char dir[] = "/tmp/ede-sysinfo-XXXXXX";
	assert(mkdtemp(dir));
	const std::string root = dir;
	write(root + "/sda/device/model", "Big Disk   \n");
	write(root + "/sda/size", "2048\n");
	write(root + "/sda/queue/rotational", "1\n");
	write(root + "/sda/removable", "0\n");
	write(root + "/loop0/size", "100\n");                  // not a disk
	write(root + "/sr0/device/model", "DVD\n");
	write(root + "/sr0/size", "0\n");                      // empty drive
	const auto found = read_disks(root);
	assert(found.size() == 1 && found[0].name == "sda" && found[0].model == "Big Disk");
	assert(found[0].size == 2048 * 512 && found[0].rotational && !found[0].removable);
	assert(read_disks(root + "/none").empty());
	std::filesystem::remove_all(root);
}

void tools() {
	std::string out;
	assert(run_tool({"sh", "-c", "echo $LC_ALL"}, 5000, out) == Run::ok && out == "C\n");
	assert(run_tool({"no-such-program-ede"}, 5000, out) == Run::missing);
	assert(run_tool({"false"}, 5000, out) == Run::failed);
	const auto start = std::chrono::steady_clock::now();
	assert(run_tool({"sleep", "20"}, 200, out) == Run::failed);
	assert(run_tool({"sh", "-c", "exec >&-; sleep 20"}, 200, out) == Run::failed);
	assert(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
}

}  // namespace

int main() {
	texts();
	lists();
	disks();
	tools();
	std::puts("ok");
	return 0;
}
