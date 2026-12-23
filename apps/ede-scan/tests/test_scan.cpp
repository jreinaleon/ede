// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#undef NDEBUG

#include "save.h"
#include "scan.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern "C" char **environ;

namespace fs = std::filesystem;
using std::string;

static string read_file(const string &path) {
	std::ifstream in(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// true if the program ran and ended well
static bool run(const std::vector<string> &argv) {
	std::vector<char *> args;
	for (const string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
	args.push_back(nullptr);
	pid_t pid = 0;
	if (posix_spawnp(&pid, args[0], nullptr, nullptr, args.data(), environ) != 0) return false;
	int status = 0;
	return waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static void test_parsing() {
	const auto devices = scan::parse_devices("epson:usb\tEpson\tPerfection\n"
	                                         "v4l:/dev/video0\tNoname\tWebcam\n\n"
	                                         "broken line\n"
	                                         "airscan:e0:Office & Co\t\t\n");
	assert(devices.size() == 2);
	assert(devices[0].name == "epson:usb" && devices[0].label == "Epson Perfection");
	assert(devices[1].label == devices[1].name);

	const auto o = scan::parse_options("All options specific to device `test:0':\n"
	                                   "  Scan mode:\n"
	                                   "    --mode Gray|Color [Gray]\n"
	                                   "    --depth 1|8|16 [8] [advanced]\n"
	                                   "    --source Flatbed|Automatic Document Feeder [Flatbed]\n"
	                                   "    --resolution 1..1200dpi (in steps of 1) [50]\n"
	                                   "    -l 0..200mm (in steps of 1) [0]\n"
	                                   "    -t 0..200mm (in steps of 1) [0]\n"
	                                   "    -x 0..215.9mm [80]\n"
	                                   "    -y 0..297.2mm [100]\n");
	assert(o.mode.present && o.mode.words.size() == 2 && o.mode.current == "Gray");
	assert(o.source.words.size() == 2 && o.source.words[1] == "Automatic Document Feeder");
	assert(o.resolution.range && o.resolution.min == 1 && o.resolution.max == 1200);
	assert(o.width.range && o.width.max == 215.9 && o.height.max == 297.2);
	const auto dpi = scan::resolutions(o.resolution);
	assert(!dpi.empty() && dpi.front() == 75 && dpi.back() == 1200);
	assert(scan::preferred_resolution(dpi, o.resolution) == 300);

	const auto words = scan::parse_options("    --resolution auto||600|150dpi [150]\n"
	                                       "    --source Flatbed [inactive]\n");
	assert(!words.source.present);
	assert((scan::resolutions(words.resolution) == std::vector<int>{150, 600}));
	assert(scan::preferred_resolution({150, 600}, words.resolution) == 150);
	assert(scan::preferred_resolution({}, words.resolution) == 0);

	assert(scan::is_feeder("ADF Duplex") && scan::is_feeder("Automatic Document Feeder"));
	assert(!scan::is_feeder("Flatbed"));

	scan::Settings s;
	s.mode = "Color";
	s.source = "Flatbed";
	s.resolution = 300;
	s.width = 210;
	s.height = 297;
	const auto argv = scan::scan_command("dev", s, o, "/tmp/a.png");
	const std::vector<string> expected = {"scanimage",   "-d",    "dev",     "--source",     "Flatbed",
	                                      "--mode",      "Color", "--resolution", "300",     "-l",
	                                      "0",           "-x",    "210.0",   "-t",           "0",
	                                      "-y",          "297.0", "--format=png", "--progress",
	                                      "--output-file=/tmp/a.png"};
	assert(argv == expected);
	s.source = "Automatic Document Feeder";
	s.width = 900;  // more than the scanner has
	const auto feeder = scan::scan_command("dev", s, o, "/tmp/a-%d.png");
	assert(feeder.back() == "--batch=/tmp/a-%d.png");
	assert(std::find(feeder.begin(), feeder.end(), "215.9") != feeder.end());
	// a scanner with no options is given none
	assert(scan::scan_command("dev", s, {}, "a").size() == 6);

	assert(scan::parse_progress("Progress: 3.0%\rProgress: 45.5%\r") == 45.5);
	assert(scan::parse_progress("nothing") == -1);
	assert(scan::last_error("scanimage: open of device failed\nProgress: 1.0%\r") ==
	       "scanimage: open of device failed");
}

static void test_saving(const string &dir) {
	using scan::Format;
	assert(scan::format_of("a.PDF") == Format::PDF && scan::format_of("a.Jpeg") == Format::JPEG);
	assert(scan::format_of("a.png") == Format::PNG && scan::format_of("x.pdf/a") == Format::UNKNOWN);
	assert(scan::numbered("/d/scan.jpg", 2) == "/d/scan-2.jpg");
	assert(scan::numbered("/d.x/scan", 1) == "/d.x/scan-1");

	scan::Image colour;
	colour.width = 300;
	colour.height = 150;
	colour.depth = 4;
	colour.dpi = 150;
	colour.pixels.assign(300 * 150 * 4, 128);
	scan::Image black;
	black.width = 17;
	black.height = 3;
	black.depth = 1;
	black.pixels.assign(17 * 3, 255);
	black.pixels[0] = 0;

	assert(scan::save_png(dir + "/a.png", colour));
	assert(read_file(dir + "/a.png").substr(1, 3) == "PNG");
	assert(scan::save_jpeg(dir + "/a.jpg", colour));
	assert(read_file(dir + "/a.jpg").substr(0, 2) == "\xff\xd8");
	assert(!scan::save_png(dir + "/missing/a.png", colour));
	assert(!scan::save_jpeg(dir + "/b.jpg", scan::Image{}));

	assert(scan::save_pdf(dir + "/a.pdf", 2, [&](std::size_t i) { return i == 0 ? colour : black; }));
	const string pdf = read_file(dir + "/a.pdf");
	assert(pdf.starts_with("%PDF-") && pdf.ends_with("%%EOF\n"));
	assert(pdf.find("/Count 2") != string::npos);
	assert(pdf.find("/MediaBox [0 0 144.00 72.00]") != string::npos);
	assert(pdf.find("/DCTDecode") != string::npos && pdf.find("/BitsPerComponent 1 ") != string::npos);
	// every entry of the table points at its object
	const std::size_t table = pdf.rfind("xref\n0 ");
	std::size_t entry = pdf.find("f \n", table) + 3;
	for (int n = 1; n <= 8; n++, entry += 20) {
		const std::size_t at = std::stoul(pdf.substr(entry, 10));
		assert(pdf.substr(at).starts_with(std::to_string(n) + " 0 obj\n"));
	}
	// a page that cannot be read leaves the old file as it was, and nothing else
	assert(!scan::save_pdf(dir + "/a.pdf", 1, [](std::size_t) { return scan::Image{}; }));
	assert(read_file(dir + "/a.pdf") == pdf);
	assert(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 3);
}

// With SANE's test backend: the commands built here really scan
static bool test_scanning(const string &dir) {
	const string config = dir + "/sane";
	fs::create_directory(config);
	std::ofstream(config + "/dll.conf") << "test\n";
	setenv("SANE_CONFIG_DIR", config.c_str(), 1);
	const string listing = dir + "/options";
	if (!run({"sh", "-c", "scanimage -d test:0 -A >\"$1\" 2>/dev/null", "sh", listing})) return false;
	const auto options = scan::parse_options(read_file(listing));
	assert(options.mode.present && options.source.present && options.resolution.present);
	assert(options.width.range && options.height.range);

	scan::Settings s;
	s.mode = "Color";
	s.source = "Flatbed";
	s.resolution = 75;
	s.width = 100;
	s.height = 150;
	assert(run(scan::scan_command("test:0", s, options, dir + "/one.png")));
	assert(read_file(dir + "/one.png").substr(1, 3) == "PNG");
	// the feeder of the test backend holds ten sheets
	s.source = "Automatic Document Feeder";
	assert(run(scan::scan_command("test:0", s, options, dir + "/many-%d.png")));
	assert(fs::exists(dir + "/many-1.png") && fs::exists(dir + "/many-10.png"));
	return true;
}

int main() {
	char name[] = "/tmp/ede-scan-test-XXXXXX";
	assert(mkdtemp(name));
	const string dir = name;
	test_parsing();
	test_saving(dir);
	const bool scanned = test_scanning(dir);
	fs::remove_all(dir);
	if (!scanned) {
		std::puts("no scanimage or no test backend: scanning skipped");
		return 77;
	}
	std::puts("ok");
	return 0;
}
