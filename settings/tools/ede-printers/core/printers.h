// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-printers asks of CUPS, over IPP with libcups and with no window. Every call blocks:
// the program makes them from a thread of its own.

#pragma once

#include <cups/cups.h>

#include <memory>
#include <string>
#include <vector>

namespace printers {

struct Level {
	std::string name;
	int percent = -1;  // -1: the printer does not know
};

struct Printer {
	std::string name, info, location, model, device, message;
	std::vector<std::string> reasons;  // printer-state-reasons, without "none"
	std::vector<Level> levels;         // ink or toner
	int state = 0;                     // IPP_PSTATE_IDLE, _PROCESSING or _STOPPED
	int jobs = 0;
	bool accepting = false;
};

struct Job {
	int id = 0;
	std::string name, user, printer;
	int state = 0;  // ipp_jstate_t
	int kbytes = 0;
	long created = 0;
};

// One option of a printer: the values it takes and the one used when a job says nothing
struct Option {
	std::string name;  // the IPP attribute: media, sides, print-color-mode, print-quality
	std::string current;
	std::vector<std::string> values;
};

struct Device {
	std::string uri, info, model, id;
};

struct Driver {
	std::string ppd, description, id;
};

// What a new printer is made of
struct Setup {
	std::string name, uri, info, location;
	std::string ppd;  // "everywhere" (driverless) or the name of a driver of the server
};

struct Status {
	bool ok = true;
	std::string error;  // the words of the server, when it refused
	explicit operator bool() const { return ok; }
};

// A queue name CUPS takes: 1 to 127 bytes, no spaces, controls, '/', '\', '?', '#' or quotes
bool valid_name(const std::string &name);
// A valid queue name made from the description of a device
std::string suggest_name(const std::string &text);
// "iso_a4_210x297mm" as "A4 (210 × 297 mm)"; a name of another shape is returned as it is
std::string media_label(const std::string &media);
// True if a printer at this address can work without a driver
bool driverless_uri(const std::string &uri);

class Server {
public:
	// False if there is no server; tried again at the next call
	bool connect();
	bool connected() const { return http != nullptr; }

	Status list(std::vector<Printer> &out, std::string &standard);
	Status jobs(const std::string &printer, bool finished, std::vector<Job> &out);

	Status set_default(const std::string &printer);
	Status pause(const std::string &printer, bool paused);
	Status accept(const std::string &printer, bool accepting);
	Status remove(const std::string &printer);
	Status add(const Setup &setup);
	Status options(const std::string &printer, std::vector<Option> &out);
	Status set_options(const std::string &printer, const std::vector<Option> &changed);
	Status test_page(const std::string &printer, const std::string &title);

	Status cancel(int job);
	Status hold(int job, bool held);

	Status devices(std::vector<Device> &out);  // takes several seconds
	Status drivers(std::vector<Driver> &out);

private:
	struct Close {
		void operator()(http_t *h) const { httpClose(h); }
	};
	std::unique_ptr<http_t, Close> http;

	Status failure();
	Status simple(ipp_op_t op, const char *resource, const std::string &printer);
	Status job_request(ipp_op_t op, int job);
};

}  // namespace printers
