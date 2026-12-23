// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PackageKit.h"

#include <algorithm>
#include <map>
#include <set>

namespace pk {

namespace {

const char *const PATH        = "/org/freedesktop/PackageKit";
const char *const TRANSACTION = "org.freedesktop.PackageKit.Transaction";

const std::chrono::seconds CALL_TIMEOUT(60);

/* exit codes of the Finished signal */
enum : std::uint32_t { EXIT_SUCCESS_ = 1, EXIT_CANCELLED = 3, EXIT_NEED_UNTRUSTED = 8 };
/* restart types of RequireRestart */
enum : std::uint32_t { RESTART_SESSION = 3, RESTART_SYSTEM = 4, RESTART_SECURITY_SESSION = 5,
                       RESTART_SECURITY_SYSTEM = 6 };
/* filters are bits: newest version, native architecture */
const std::uint64_t FILTER_NEWEST_ARCH = (1ull << 16) | (1ull << 18);

}

std::string Package::field(int n) const {
	std::string::size_type from = 0;
	for(; n > 0; n--) {
		from = id.find(';', from);
		if(from == std::string::npos) return {};
		from++;
	}
	return id.substr(from, id.find(';', from) - from);
}

struct Client::Transaction {
	std::unique_ptr<sdbus::IProxy> proxy;
	Result result;
	std::set<std::pair<std::uint32_t, std::string>> seen;
	Done done;
	Progress progress;
	int percent = -1;
	std::uint32_t status = 0;
	std::string package;
	bool cancelled = false;

	void report() {
		if(progress) progress(percent, status, package);
	}

	void add(std::uint32_t info, const std::string &id, const std::string &summary) {
		/* PackageKit 1.3 puts the severity of an update in the high half */
		info &= 0xffff;
		Package p{info, id, summary};
		package = p.name();
		if(seen.insert({info, id}).second)
			result.packages.push_back(std::move(p));
		report();
	}
};

Client::Client(sdbus::IConnection &bus, std::string locale, bool background)
	: bus_(bus), locale_(std::move(locale)), background_(background) {
	daemon_ = sdbus::createProxy(bus_, sdbus::ServiceName{SERVICE}, sdbus::ObjectPath{PATH});

	matches_.push_back(bus_.addMatch("type='signal',sender='org.freedesktop.PackageKit',"
	                                 "interface='org.freedesktop.PackageKit',member='UpdatesChanged'",
	                                 [this](sdbus::Message) { if(changed_) changed_(); }, sdbus::return_slot));

	/* the daemon died in the middle of a request: nothing more will come */
	matches_.push_back(bus_.addMatch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
	                                 "arg0='org.freedesktop.PackageKit'",
	                                 [this](sdbus::Message m) {
	                                     std::string name, before, after;
	                                     m >> name >> before >> after;
	                                     if(!before.empty() && after.empty())
	                                         finish(Outcome::Failed);
	                                 }, sdbus::return_slot));
}

Client::~Client() = default;

bool Client::start(Invoke invoke, Done done, Progress progress) {
	if(current_) return false;

	last_.reset();
	current_ = std::make_shared<Transaction>();
	current_->done = std::move(done);
	current_->progress = std::move(progress);

	std::weak_ptr<Transaction> weak = current_;
	try {
		daemon_->callMethodAsync("CreateTransaction").onInterface(SERVICE).withTimeout(CALL_TIMEOUT)
			.uponReplyInvoke([this, weak, invoke](std::optional<sdbus::Error> error, const sdbus::ObjectPath &path) {
				auto t = weak.lock();
				if(!t || t != current_) return;
				if(error)
					finish(Outcome::Unavailable, error->getMessage());
				else if(t->cancelled)
					finish(Outcome::Cancelled);
				else
					run(path, invoke);
			});
	} catch(const sdbus::Error &e) {
		finish(Outcome::Unavailable, e.getMessage());
	}
	return true;
}

void Client::run(const sdbus::ObjectPath &path, const Invoke &invoke) {
	auto t = current_;
	Transaction *tp = t.get();
	try {
		t->proxy = sdbus::createProxy(bus_, sdbus::ServiceName{SERVICE}, path);
		auto &proxy = *t->proxy;

		proxy.uponSignal("Package").onInterface(TRANSACTION)
			.call([tp](std::uint32_t info, const std::string &id, const std::string &summary) {
				tp->add(info, id, summary);
			});
		proxy.uponSignal("Packages").onInterface(TRANSACTION)
			.call([tp](const std::vector<sdbus::Struct<std::uint32_t, std::string, std::string>> &list) {
				for(const auto &p : list)
					tp->add(std::get<0>(p), std::get<1>(p), std::get<2>(p));
			});
		proxy.uponSignal("ErrorCode").onInterface(TRANSACTION)
			.call([tp](std::uint32_t, const std::string &details) { tp->result.error = details; });
		proxy.uponSignal("RequireRestart").onInterface(TRANSACTION)
			.call([tp](std::uint32_t type, const std::string &) {
				if(type == RESTART_SESSION || type == RESTART_SECURITY_SESSION) tp->result.restart_session = true;
				if(type == RESTART_SYSTEM || type == RESTART_SECURITY_SYSTEM) tp->result.restart_system = true;
			});
		proxy.uponSignal("PropertiesChanged").onInterface("org.freedesktop.DBus.Properties")
			.call([tp](const std::string &, const std::map<std::string, sdbus::Variant> &changed,
			           const std::vector<std::string> &) {
				bool any = false;
				for(const auto &[name, value] : changed) {
					if(!value.containsValueOfType<std::uint32_t>()) continue;
					if(name == "Percentage") {
						const auto v = value.get<std::uint32_t>();
						tp->percent = v <= 100 ? static_cast<int>(v) : -1;
						any = true;
					} else if(name == "Status") {
						tp->status = value.get<std::uint32_t>();
						any = true;
					}
				}
				if(any) tp->report();
			});
		proxy.uponSignal("Finished").onInterface(TRANSACTION)
			.call([this, tp](std::uint32_t exit, std::uint32_t) {
				if(current_.get() != tp) return;
				finish(exit == EXIT_SUCCESS_     ? Outcome::Ok
				       : exit == EXIT_CANCELLED  ? Outcome::Cancelled
				       : exit == EXIT_NEED_UNTRUSTED ? Outcome::Untrusted : Outcome::Failed,
				       tp->result.error);
			});

		std::vector<std::string> hints{std::string("background=") + (background_ ? "true" : "false"),
		                               std::string("interactive=") + (background_ ? "false" : "true")};
		if(!locale_.empty()) hints.push_back("locale=" + locale_);
		try {
			proxy.callMethod("SetHints").onInterface(TRANSACTION).withTimeout(CALL_TIMEOUT).withArguments(hints);
		} catch(const sdbus::Error &) {
			/* only hints */
		}

		std::weak_ptr<Transaction> weak = t;
		invoke(proxy, [this, weak](std::optional<sdbus::Error> error) {
			auto mine = weak.lock();
			if(error && mine && mine == current_)
				finish(Outcome::Failed, error->getMessage());
		});
	} catch(const sdbus::Error &e) {
		finish(Outcome::Failed, e.getMessage());
	}
}

void Client::finish(Outcome outcome, std::string error) {
	if(!current_) return;
	/* the proxy may be the one whose signal is being handled: kept until the next request */
	last_ = std::move(current_);
	current_.reset();

	Result result = std::move(last_->result);
	result.outcome = outcome;
	result.error = std::move(error);
	Done done = std::move(last_->done);
	if(done) done(result);
}

void Client::cancel() {
	if(!current_) return;
	current_->cancelled = true;
	if(!current_->proxy) return;
	try {
		current_->proxy->callMethodAsync("Cancel").onInterface(TRANSACTION)
			.uponReplyInvoke([](std::optional<sdbus::Error>) {});
	} catch(const sdbus::Error &) {
	}
}

#define CALL(method, ...) \
	[=](sdbus::IProxy &proxy, std::function<void(std::optional<sdbus::Error>)> reply) { \
		proxy.callMethodAsync(method).onInterface(TRANSACTION).withTimeout(CALL_TIMEOUT) \
			.withArguments(__VA_ARGS__) \
			.uponReplyInvoke([reply](std::optional<sdbus::Error> e) { reply(std::move(e)); }); \
	}

bool Client::refresh(bool force, Done done, Progress progress) {
	return start(CALL("RefreshCache", force), std::move(done), std::move(progress));
}

bool Client::updates(Done done, Progress progress) {
	const std::uint64_t filter = 0;
	return start(CALL("GetUpdates", filter), std::move(done), std::move(progress));
}

bool Client::search(const std::string &text, Done done, Progress progress) {
	const std::vector<std::string> values{text};
	return start(CALL("SearchNames", FILTER_NEWEST_ARCH, values), std::move(done), std::move(progress));
}

bool Client::install(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress) {
	return start(CALL("InstallPackages", flags, ids), std::move(done), std::move(progress));
}

bool Client::update(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress) {
	return start(CALL("UpdatePackages", flags, ids), std::move(done), std::move(progress));
}

bool Client::remove(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress) {
	const bool allow_deps = true, autoremove = false;
	return start(CALL("RemovePackages", flags, ids, allow_deps, autoremove), std::move(done), std::move(progress));
}

}
