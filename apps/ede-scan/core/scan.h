// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What is asked to scanimage (SANE) and what is read from its answers. No window here.

#ifndef EDE_SCAN_CORE_SCAN_H
#define EDE_SCAN_CORE_SCAN_H

#include <string>
#include <vector>

namespace scan {

struct Device {
	std::string name;   // what -d takes
	std::string label;  // vendor and model
};

// An option of the scanner: a list of words, or a range of numbers
struct Choices {
	bool present = false;  // the scanner has it and it is active
	std::vector<std::string> words;
	bool range = false;
	double min = 0, max = 0;
	std::string current;
};

struct Options {
	Choices mode, source, resolution, left, top, width, height;
};

struct Settings {
	std::string mode, source;  // empty: the scanner's own
	int resolution = 0;        // 0: the scanner's own
	double width = 0, height = 0;  // millimetres; 0: the scanner's own
};

// The format given to "scanimage -f" for the list of scanners
extern const char *const DEVICE_FORMAT;

// The list of scanners. Cameras (the v4l backend) are left out.
std::vector<Device> parse_devices(const std::string &output);

// The answer of "scanimage -d DEVICE -A"
Options parse_options(const std::string &output);

// The resolutions to offer, in order, and the one to start with
std::vector<int> resolutions(const Choices &c);
int preferred_resolution(const std::vector<int> &offered, const Choices &c);

// A source that feeds sheets one after another
bool is_feeder(const std::string &source);

// The command that lists the options
std::vector<std::string> options_command(const std::string &device, const std::string &source);

// The command that scans. `target` is a PNG file, or a pattern with %d for a feeder.
// `have` says which options the scanner takes.
std::vector<std::string> scan_command(const std::string &device, const Settings &s, const Options &have,
                                      const std::string &target);

// The last "Progress: N%" in what scanimage has written, 0 to 100; -1 if none
double parse_progress(const std::string &errors);

// The line that says why it failed (the last one that is not progress)
std::string last_error(const std::string &errors);

}  // namespace scan

#endif
