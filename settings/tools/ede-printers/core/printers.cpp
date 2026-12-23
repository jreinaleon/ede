// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "printers.h"


#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace printers {

namespace {

struct Delete {
	void operator()(ipp_t *i) const { ippDelete(i); }
};
using Ipp = std::unique_ptr<ipp_t, Delete>;

std::string printer_uri(const std::string &printer) {
	char uri[HTTP_MAX_URI];
	httpAssembleURIf(HTTP_URI_CODING_ALL, uri, sizeof uri, "ipp", nullptr, "localhost", 0, "/printers/%s",
			 printer.c_str());
	return uri;
}

// A request with the two things every one carries: who asks and, if given, about which printer
ipp_t *request(ipp_op_t op, const std::string &printer = {}) {
	ipp_t *r = ippNewRequest(op);
	if (!printer.empty())
		ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr, printer_uri(printer).c_str());
	ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name", nullptr, cupsUser());
	return r;
}

template <std::size_t N>
void wanted(ipp_t *r, const char *const (&names)[N]) {
	ippAddStrings(r, IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes", static_cast<int>(N), nullptr,
		      names);
}

std::string text(ipp_attribute_t *a, int i = 0) {
	const char *s = ippGetString(a, i, nullptr);
	return s ? s : "";
}

// Calls first(), then one(attribute) for each attribute of each group of the answer
template <typename First, typename One, typename Last>
void each_group(ipp_t *answer, ipp_tag_t group, First first, One one, Last last) {
	ipp_attribute_t *a = ippFirstAttribute(answer);
	while (a) {
		while (a && ippGetGroupTag(a) != group) a = ippNextAttribute(answer);
		if (!a) break;
		first();
		for (; a && ippGetGroupTag(a) == group; a = ippNextAttribute(answer))
			if (ippGetName(a)) one(std::string(ippGetName(a)), a);
		last();
	}
}

bool bad(ipp_status_t s) { return s >= IPP_STATUS_REDIRECTION_OTHER_SITE; }

}  // namespace

bool valid_name(const std::string &name) {
	if (name.empty() || name.size() > 127) return false;
	for (unsigned char c : name)
		if (c <= ' ' || c == 127 || std::strchr("/\\?#'\"", c)) return false;
	return true;
}

std::string suggest_name(const std::string &from) {
	std::string out;
	for (unsigned char c : from) {
		const bool keep = c >= 128 || std::isalnum(c) || c == '-' || c == '.';
		if (keep) out += static_cast<char>(c);
		else if (!out.empty() && out.back() != '_') out += '_';
		if (out.size() >= 60) break;
	}
	// not in the middle of a character
	while (!out.empty() && (static_cast<unsigned char>(out.back()) >= 128) && out.size() >= 60) out.pop_back();
	while (!out.empty() && out.back() == '_') out.pop_back();
	return out.empty() ? "printer" : out;
}

std::string media_label(const std::string &media) {
	// PWG 5101.1 self-describing names: class_name_WIDTHxHEIGHTunit
	const auto first = media.find('_'), last = media.rfind('_');
	if (first == std::string::npos || first == last) return media;
	std::string name = media.substr(first + 1, last - first - 1), size = media.substr(last + 1);
	if (size.size() < 3 || (!size.ends_with("mm") && !size.ends_with("in"))) return media;
	const std::string unit = size.substr(size.size() - 2);
	size.resize(size.size() - 2);
	const auto x = size.find('x');
	if (x == std::string::npos || name.empty()) return media;
	// ISO and JIS sizes are written in capitals (A4, B5), the others as a word
	if (name.size() <= 3 && (media.starts_with("iso_") || media.starts_with("jis_")))
		for (char &c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	else name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
	for (char &c : name)
		if (c == '-') c = ' ';
	return name + " (" + size.substr(0, x) + " \u00d7 " + size.substr(x + 1) + " " + unit + ")";
}

bool driverless_uri(const std::string &uri) {
	return uri.starts_with("ipp://") || uri.starts_with("ipps://") || uri.starts_with("dnssd://");
}

bool Server::connect() {
	if (http) return true;
	http.reset(httpConnect2(cupsServer(), ippPort(), nullptr, AF_UNSPEC, cupsEncryption(), 1, 3000, nullptr));
	// a server that stops answering must not hold the thread for ever
	if (http) httpSetTimeout(http.get(), 30.0, nullptr, nullptr);
	return http != nullptr;
}

Status Server::failure() {
	const ipp_status_t code = cupsLastError();
	const char *words = cupsLastErrorString();
	Status s{false, words && *words ? words : ippErrorString(code)};
	// a broken connection is opened again at the next call
	if (code == IPP_STATUS_ERROR_SERVICE_UNAVAILABLE || code == IPP_STATUS_ERROR_INTERNAL) http.reset();
	return s;
}

Status Server::list(std::vector<Printer> &out, std::string &standard) {
	out.clear();
	standard.clear();
	if (!connect()) return {false, ""};
	static const char *const names[] = {
	    "printer-name",   "printer-info",          "printer-location",      "printer-make-and-model",
	    "device-uri",     "printer-state",         "printer-state-reasons", "printer-state-message",
	    "queued-job-count", "printer-is-accepting-jobs", "marker-names",    "marker-levels"};
	ipp_t *r = request(IPP_OP_CUPS_GET_PRINTERS);
	wanted(r, names);
	const Ipp answer(cupsDoRequest(http.get(), r, "/"));
	// "not found" is a server with no printers
	if (cupsLastError() != IPP_STATUS_ERROR_NOT_FOUND) {
		if (!answer || bad(cupsLastError())) return failure();
		Printer p;
		std::vector<int> levels;
		std::vector<std::string> marks;
		each_group(
		    answer.get(), IPP_TAG_PRINTER,
		    [&] {
			    p = {};
			    levels.clear();
			    marks.clear();
		    },
		    [&](const std::string &n, ipp_attribute_t *a) {
			    if (n == "printer-name") p.name = text(a);
			    else if (n == "printer-info") p.info = text(a);
			    else if (n == "printer-location") p.location = text(a);
			    else if (n == "printer-make-and-model") p.model = text(a);
			    else if (n == "device-uri") p.device = text(a);
			    else if (n == "printer-state") p.state = ippGetInteger(a, 0);
			    else if (n == "printer-state-message") p.message = text(a);
			    else if (n == "queued-job-count") p.jobs = ippGetInteger(a, 0);
			    else if (n == "printer-is-accepting-jobs") p.accepting = ippGetBoolean(a, 0);
			    else if (n == "printer-state-reasons") {
				    for (int i = 0; i < ippGetCount(a); i++)
					    if (text(a, i) != "none") p.reasons.push_back(text(a, i));
			    } else if (n == "marker-names") {
				    for (int i = 0; i < ippGetCount(a); i++) marks.push_back(text(a, i));
			    } else if (n == "marker-levels") {
				    for (int i = 0; i < ippGetCount(a); i++) levels.push_back(ippGetInteger(a, i));
			    }
		    },
		    [&] {
			    for (std::size_t i = 0; i < marks.size() && i < levels.size(); i++)
				    p.levels.push_back({marks[i], levels[i] > 100 ? -1 : levels[i]});
			    if (!p.name.empty()) out.push_back(p);
		    });
	}

	const Ipp def(cupsDoRequest(http.get(), request(IPP_OP_CUPS_GET_DEFAULT), "/"));
	if (def)
		if (ipp_attribute_t *a = ippFindAttribute(def.get(), "printer-name", IPP_TAG_NAME)) standard = text(a);
	return {};
}

Status Server::jobs(const std::string &printer, bool finished, std::vector<Job> &out) {
	out.clear();
	if (!connect()) return {false, ""};
	static const char *const names[] = {"job-id",    "job-name",     "job-originating-user-name",
					    "job-state", "job-k-octets", "time-at-creation",
					    "job-printer-uri"};
	ipp_t *r = request(IPP_OP_GET_JOBS, printer);
	ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "which-jobs", nullptr, finished ? "all" : "not-completed");
	ippAddInteger(r, IPP_TAG_OPERATION, IPP_TAG_INTEGER, "limit", 200);
	wanted(r, names);
	const Ipp answer(cupsDoRequest(http.get(), r, "/"));
	if (!answer || bad(cupsLastError())) return failure();
	Job j;
	each_group(
	    answer.get(), IPP_TAG_JOB, [&] { j = {}; },
	    [&](const std::string &n, ipp_attribute_t *a) {
		    if (n == "job-id") j.id = ippGetInteger(a, 0);
		    else if (n == "job-name") j.name = text(a);
		    else if (n == "job-originating-user-name") j.user = text(a);
		    else if (n == "job-state") j.state = ippGetInteger(a, 0);
		    else if (n == "job-k-octets") j.kbytes = ippGetInteger(a, 0);
		    else if (n == "time-at-creation") j.created = ippGetInteger(a, 0);
	    },
	    [&] {
		    j.printer = printer;
		    if (j.id > 0) out.push_back(j);
	    });
	return {};
}

Status Server::simple(ipp_op_t op, const char *resource, const std::string &printer) {
	if (!connect()) return {false, ""};
	ippDelete(cupsDoRequest(http.get(), request(op, printer), resource));
	return bad(cupsLastError()) ? failure() : Status{};
}

Status Server::set_default(const std::string &printer) {
	return simple(IPP_OP_CUPS_SET_DEFAULT, "/admin/", printer);
}

Status Server::pause(const std::string &printer, bool paused) {
	return simple(paused ? IPP_OP_PAUSE_PRINTER : IPP_OP_RESUME_PRINTER, "/admin/", printer);
}

Status Server::accept(const std::string &printer, bool accepting) {
	return simple(accepting ? IPP_OP_CUPS_ACCEPT_JOBS : IPP_OP_CUPS_REJECT_JOBS, "/admin/", printer);
}

Status Server::remove(const std::string &printer) {
	return simple(IPP_OP_CUPS_DELETE_PRINTER, "/admin/", printer);
}

Status Server::add(const Setup &setup) {
	if (!valid_name(setup.name) || setup.uri.empty() || setup.ppd.empty()) return {false, ""};
	if (!connect()) return {false, ""};
	// only for a new queue: the same request would change one there is
	ippDelete(cupsDoRequest(http.get(), request(IPP_OP_GET_PRINTER_ATTRIBUTES, setup.name), "/"));
	if (cupsLastError() != IPP_STATUS_ERROR_NOT_FOUND)
		return bad(cupsLastError()) ? failure() : Status{false, "printer-already-exists"};
	ipp_t *r = request(IPP_OP_CUPS_ADD_MODIFY_PRINTER, setup.name);
	ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_NAME, "ppd-name", nullptr, setup.ppd.c_str());
	ippAddString(r, IPP_TAG_PRINTER, IPP_TAG_URI, "device-uri", nullptr, setup.uri.c_str());
	ippAddString(r, IPP_TAG_PRINTER, IPP_TAG_TEXT, "printer-info", nullptr, setup.info.c_str());
	ippAddString(r, IPP_TAG_PRINTER, IPP_TAG_TEXT, "printer-location", nullptr, setup.location.c_str());
	ippAddBoolean(r, IPP_TAG_PRINTER, "printer-is-accepting-jobs", 1);
	ippAddInteger(r, IPP_TAG_PRINTER, IPP_TAG_ENUM, "printer-state", IPP_PSTATE_IDLE);
	ippDelete(cupsDoRequest(http.get(), r, "/admin/"));
	if (!bad(cupsLastError())) return {};
	// when the driver cannot be made (printer off, say) the server keeps a queue without one
	const Status why = failure();
	remove(setup.name);
	return why;
}

Status Server::options(const std::string &printer, std::vector<Option> &out) {
	out.clear();
	if (!connect()) return {false, ""};
	static const char *const names[] = {"media-supported",	"media-default",
					    "sides-supported",	"sides-default",
					    "print-color-mode-supported", "print-color-mode-default",
					    "print-quality-supported",    "print-quality-default"};
	ipp_t *r = request(IPP_OP_GET_PRINTER_ATTRIBUTES, printer);
	wanted(r, names);
	const Ipp answer(cupsDoRequest(http.get(), r, "/"));
	if (!answer || bad(cupsLastError())) return failure();
	for (const char *name : {"media", "sides", "print-color-mode", "print-quality"}) {
		Option o{name, {}, {}};
		ipp_attribute_t *all = ippFindAttribute(answer.get(), (o.name + "-supported").c_str(), IPP_TAG_ZERO);
		ipp_attribute_t *def = ippFindAttribute(answer.get(), (o.name + "-default").c_str(), IPP_TAG_ZERO);
		if (!all) continue;
		const bool number = ippGetValueTag(all) == IPP_TAG_ENUM || ippGetValueTag(all) == IPP_TAG_INTEGER;
		for (int i = 0; i < ippGetCount(all); i++) {
			const std::string v = number ? std::to_string(ippGetInteger(all, i)) : text(all, i);
			// custom sizes are a range, not a paper to choose
			if (!v.empty() && !v.starts_with("custom_")) o.values.push_back(v);
		}
		if (def) o.current = number ? std::to_string(ippGetInteger(def, 0)) : text(def);
		if (o.values.size() > 1) out.push_back(std::move(o));
	}
	return {};
}

Status Server::set_options(const std::string &printer, const std::vector<Option> &changed) {
	if (changed.empty()) return {};
	if (!connect()) return {false, ""};
	ipp_t *r = request(IPP_OP_CUPS_ADD_MODIFY_PRINTER, printer);
	for (const Option &o : changed) {
		const std::string name = o.name + "-default";
		if (o.name == "print-quality")
			ippAddInteger(r, IPP_TAG_PRINTER, IPP_TAG_ENUM, name.c_str(), std::atoi(o.current.c_str()));
		else
			ippAddString(r, IPP_TAG_PRINTER, IPP_TAG_KEYWORD, name.c_str(), nullptr, o.current.c_str());
	}
	ippDelete(cupsDoRequest(http.get(), r, "/admin/"));
	return bad(cupsLastError()) ? failure() : Status{};
}

Status Server::test_page(const std::string &printer, const std::string &title) {
	if (!connect()) return {false, ""};
	const char *datadir = std::getenv("CUPS_DATADIR");
	std::ifstream file(std::string(datadir ? datadir : "/usr/share/cups/data") + "/default-testpage.pdf",
			   std::ios::binary);
	const char *format = CUPS_FORMAT_PDF;
	std::string page;
	if (file) page.assign(std::istreambuf_iterator<char>(file), {});
	if (page.empty()) {
		format = CUPS_FORMAT_TEXT;
		page = title + "\n\n" + printer + "\n";
	}
	const int job = cupsCreateJob(http.get(), printer.c_str(), title.c_str(), 0, nullptr);
	if (job <= 0) return failure();
	if (cupsStartDocument(http.get(), printer.c_str(), job, title.c_str(), format, 1) != HTTP_STATUS_CONTINUE ||
	    cupsWriteRequestData(http.get(), page.data(), page.size()) != HTTP_STATUS_CONTINUE) {
		Status s = failure();
		http.reset();
		return s;
	}
	return bad(cupsFinishDocument(http.get(), printer.c_str())) ? failure() : Status{};
}

Status Server::job_request(ipp_op_t op, int job) {
	if (!connect()) return {false, ""};
	ipp_t *r = ippNewRequest(op);
	char uri[64];
	std::snprintf(uri, sizeof uri, "ipp://localhost/jobs/%d", job);
	ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_URI, "job-uri", nullptr, uri);
	ippAddString(r, IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name", nullptr, cupsUser());
	ippDelete(cupsDoRequest(http.get(), r, "/jobs/"));
	return bad(cupsLastError()) ? failure() : Status{};
}

Status Server::cancel(int job) { return job_request(IPP_OP_CANCEL_JOB, job); }

Status Server::hold(int job, bool held) {
	return job_request(held ? IPP_OP_HOLD_JOB : IPP_OP_RELEASE_JOB, job);
}

Status Server::devices(std::vector<Device> &out) {
	out.clear();
	if (!connect()) return {false, ""};
	ipp_t *r = request(IPP_OP_CUPS_GET_DEVICES);
	ippAddInteger(r, IPP_TAG_OPERATION, IPP_TAG_INTEGER, "timeout", 10);
	const Ipp answer(cupsDoRequest(http.get(), r, "/"));
	if (!answer || bad(cupsLastError())) return failure();
	Device d;
	each_group(
	    answer.get(), IPP_TAG_PRINTER, [&] { d = {}; },
	    [&](const std::string &n, ipp_attribute_t *a) {
		    if (n == "device-uri") d.uri = text(a);
		    else if (n == "device-info") d.info = text(a);
		    else if (n == "device-make-and-model") d.model = text(a);
		    else if (n == "device-id") d.id = text(a);
	    },
	    [&] {
		    // a bare scheme ("socket", "lpd") is a way to connect, not a printer found
		    if (d.uri.find(':') != std::string::npos) out.push_back(d);
	    });
	return {};
}

Status Server::drivers(std::vector<Driver> &out) {
	out.clear();
	if (!connect()) return {false, ""};
	static const char *const names[] = {"ppd-name", "ppd-make-and-model", "ppd-device-id"};
	ipp_t *r = request(IPP_OP_CUPS_GET_PPDS);
	wanted(r, names);
	const Ipp answer(cupsDoRequest(http.get(), r, "/"));
	if (!answer || bad(cupsLastError())) return failure();
	Driver d;
	each_group(
	    answer.get(), IPP_TAG_PRINTER, [&] { d = {}; },
	    [&](const std::string &n, ipp_attribute_t *a) {
		    if (n == "ppd-name") d.ppd = text(a);
		    else if (n == "ppd-make-and-model") d.description = text(a);
		    else if (n == "ppd-device-id") d.id = text(a);
	    },
	    [&] {
		    if (!d.ppd.empty() && d.ppd != "everywhere") out.push_back(d);
	    });
	return {};
}

}  // namespace printers
