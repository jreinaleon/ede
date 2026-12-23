// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "scan.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>

namespace scan {

const char *const DEVICE_FORMAT = "%d\t%v\t%m%n";

namespace {

// Safeguard: no scanner goes beyond these
constexpr double MAX_DPI = 20000;

std::vector<std::string> split(std::string_view text, char separator) {
	std::vector<std::string> out;
	for (std::size_t pos = 0;;) {
		const std::size_t end = text.find(separator, pos);
		out.emplace_back(text.substr(pos, end == std::string_view::npos ? end : end - pos));
		if (end == std::string_view::npos) return out;
		pos = end + 1;
	}
}

std::string trim(std::string_view s) {
	const std::size_t a = s.find_first_not_of(" \t\r");
	if (a == std::string_view::npos) return {};
	return std::string(s.substr(a, s.find_last_not_of(" \t\r") - a + 1));
}

// the number at the start of `s`, whatever follows it (a unit); locale independent
bool number(std::string_view s, double &value) {
	const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
	return error == std::errc() && end != s.data() && std::isfinite(value);
}

std::string mm(double value) {
	char buf[32];
	const auto [end, error] = std::to_chars(buf, buf + sizeof(buf), value, std::chars_format::fixed, 1);
	return error == std::errc() ? std::string(buf, end) : std::string("0");
}

// "Gray|Color [Gray]", "1..1200dpi (in steps of 1) [50]", "75|150|300dpi [75]"
Choices parse_value(std::string text) {
	Choices c;
	// the current value is in the last brackets
	std::string current;
	if (!text.empty() && text.back() == ']') {
		const std::size_t open = text.rfind('[');
		if (open != std::string::npos) {
			current = text.substr(open + 1, text.size() - open - 2);
			text = trim(std::string_view(text).substr(0, open));
		}
	}
	if (current == "inactive") return c;
	c.present = true;
	c.current = current;
	if (const std::size_t steps = text.rfind(" (in "); steps != std::string::npos) text.erase(steps);

	const std::size_t dots = text.find("..");
	if (dots != std::string::npos && text.find('|') == std::string::npos) {
		double low = 0, high = 0;
		const std::string_view view = text;
		if (number(view.substr(0, dots), low) && number(view.substr(dots + 2), high) && high >= low) {
			c.range = true;
			c.min = low;
			c.max = high;
			return c;
		}
	}
	for (std::string &word : split(text, '|'))
		if (!word.empty()) c.words.push_back(std::move(word));
	return c;
}

}  // namespace

std::vector<Device> parse_devices(const std::string &output) {
	std::vector<Device> devices;
	for (const std::string &line : split(output, '\n')) {
		const std::vector<std::string> field = split(line, '\t');
		if (field.size() != 3 || field[0].empty() || field[0].starts_with("v4l:")) continue;
		std::string label = trim(field[1] + " " + field[2]);
		devices.push_back({field[0], label.empty() ? field[0] : label});
	}
	return devices;
}

Options parse_options(const std::string &output) {
	Options o;
	const std::pair<std::string_view, Choices *> wanted[] = {
	    {"--mode ", &o.mode},   {"--source ", &o.source}, {"--resolution ", &o.resolution},
	    {"-l ", &o.left},       {"-t ", &o.top},          {"-x ", &o.width},
	    {"-y ", &o.height}};
	for (const std::string &raw : split(output, '\n')) {
		const std::string line = trim(raw);
		for (const auto &[prefix, into] : wanted)
			if (line.starts_with(prefix)) *into = parse_value(trim(std::string_view(line).substr(prefix.size())));
	}
	return o;
}

std::vector<int> resolutions(const Choices &c) {
	std::vector<int> out;
	if (!c.present) return out;
	if (c.range) {
		for (const int dpi : {75, 100, 150, 200, 300, 600, 1200, 2400, 4800})
			if (dpi >= c.min && dpi <= c.max) out.push_back(dpi);
		if (out.empty() && c.min >= 1 && c.min <= MAX_DPI) out.push_back(static_cast<int>(c.min));
	} else
		for (const std::string &word : c.words) {
			double value = 0;
			if (number(word, value) && value >= 1 && value <= MAX_DPI) out.push_back(static_cast<int>(value));
		}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}

int preferred_resolution(const std::vector<int> &offered, const Choices &c) {
	if (std::find(offered.begin(), offered.end(), 300) != offered.end()) return 300;
	double value = 0;
	if (number(c.current, value) && std::find(offered.begin(), offered.end(), static_cast<int>(value)) != offered.end())
		return static_cast<int>(value);
	return offered.empty() ? 0 : offered.back();
}

bool is_feeder(const std::string &source) {
	std::string low = source;
	for (char &ch : low)
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	return low.find("adf") != std::string::npos || low.find("feeder") != std::string::npos;
}

std::vector<std::string> options_command(const std::string &device, const std::string &source) {
	std::vector<std::string> argv = {"scanimage", "-d", device};
	if (!source.empty()) argv.insert(argv.end(), {"--source", source});
	argv.push_back("-A");
	return argv;
}

std::vector<std::string> scan_command(const std::string &device, const Settings &s, const Options &have,
                                      const std::string &target) {
	std::vector<std::string> argv = {"scanimage", "-d", device};
	// the source first: it decides what the others may be
	if (have.source.present && !s.source.empty()) argv.insert(argv.end(), {"--source", s.source});
	if (have.mode.present && !s.mode.empty()) argv.insert(argv.end(), {"--mode", s.mode});
	if (have.resolution.present && s.resolution > 0)
		argv.insert(argv.end(), {"--resolution", std::to_string(s.resolution)});
	const auto side = [&](const Choices &position, const Choices &length, double wanted, const char *p,
	                      const char *l) {
		if (!length.present || !length.range || wanted <= 0) return;
		if (position.present) argv.insert(argv.end(), {p, "0"});
		argv.insert(argv.end(), {l, mm(std::clamp(wanted, length.min, length.max))});
	};
	side(have.left, have.width, s.width, "-l", "-x");
	side(have.top, have.height, s.height, "-t", "-y");
	argv.insert(argv.end(), {"--format=png", "--progress"});
	if (have.source.present && is_feeder(s.source))
		argv.push_back("--batch=" + target);
	else
		argv.push_back("--output-file=" + target);
	return argv;
}

double parse_progress(const std::string &errors) {
	const std::size_t at = errors.rfind("Progress: ");
	double value = 0;
	if (at == std::string::npos || !number(std::string_view(errors).substr(at + 10), value)) return -1;
	return std::clamp(value, 0.0, 100.0);
}

std::string last_error(const std::string &errors) {
	std::string found;
	std::string text = errors;
	std::replace(text.begin(), text.end(), '\r', '\n');
	for (const std::string &raw : split(text, '\n')) {
		const std::string line = trim(raw);
		if (!line.empty() && !line.starts_with("Progress:")) found = line;
	}
	return found;
}

}  // namespace scan
