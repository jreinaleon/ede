// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * PackageKit over D-Bus (system bus), for the program ede-updates and its panel applet.
 *
 * Every request is one transaction of PackageKit: it never blocks the caller and reports
 * through callbacks, which run when the owner of the connection processes it (with
 * edelib::SdbusFltk, inside the FLTK loop). The library shows no text of its own.
 */
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace pk {

inline constexpr const char *SERVICE = "org.freedesktop.PackageKit";

/* values of PackageKit (pk-enum.h) */
enum Info : std::uint32_t {
	INSTALLED = 1, AVAILABLE = 2, SECURITY = 8, BLOCKED = 9, DOWNLOADING = 10, UPDATING = 11,
	INSTALLING = 12, REMOVING = 13, OBSOLETING = 15, REINSTALLING = 19, DOWNGRADING = 20
};
enum Status : std::uint32_t {
	WAIT = 1, REMOVE = 6, REFRESH_CACHE = 7, DOWNLOAD = 8, INSTALL = 9, UPDATE = 10,
	CLEANUP = 11, DEP_RESOLVE = 13, COMMIT = 16, WAITING_FOR_LOCK = 30, WAITING_FOR_AUTH = 31
};
inline constexpr std::uint64_t ONLY_TRUSTED = 1u << 1;
inline constexpr std::uint64_t SIMULATE     = 1u << 2;

struct Package {
	std::uint32_t info = 0;
	std::string   id;      /* name;version;architecture;origin */
	std::string   summary;

	std::string name() const    { return field(0); }
	std::string version() const { return field(1); }
	std::string arch() const    { return field(2); }

private:
	std::string field(int n) const;
};

enum class Outcome { Ok, Failed, Cancelled, Untrusted, Unavailable };

struct Result {
	Outcome              outcome = Outcome::Ok;
	std::string          error;    /* message of PackageKit, may be empty */
	std::vector<Package> packages; /* what it reported, without repetitions */
	bool                 restart_session = false;
	bool                 restart_system = false;

	explicit operator bool() const { return outcome == Outcome::Ok; }
};

class Client {
public:
	using Done = std::function<void(const Result &)>;
	/* percent is -1 when unknown; package is the name of the one being handled, or empty */
	using Progress = std::function<void(int percent, std::uint32_t status, const std::string &package)>;

	/* background: a check nobody asked for; polkit never asks for a password then */
	Client(sdbus::IConnection &bus, std::string locale, bool background);
	~Client();
	Client(const Client &) = delete;
	Client &operator=(const Client &) = delete;

	/* updates were installed or the lists changed, by this program or another one */
	void on_updates_changed(std::function<void()> callback) { changed_ = std::move(callback); }

	/* one request runs at a time; a new one is refused (false) while busy() */
	bool busy() const { return current_ != nullptr; }
	/* ends the running request as soon as PackageKit allows it */
	void cancel();

	bool refresh(bool force, Done done, Progress progress = {});
	bool updates(Done done, Progress progress = {});
	bool search(const std::string &text, Done done, Progress progress = {});
	bool install(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress = {});
	bool update(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress = {});
	/* also removes what depends on them: simulate first and show it */
	bool remove(const std::vector<std::string> &ids, std::uint64_t flags, Done done, Progress progress = {});

private:
	struct Transaction;
	using Invoke = std::function<void(sdbus::IProxy &, std::function<void(std::optional<sdbus::Error>)>)>;

	bool start(Invoke invoke, Done done, Progress progress);
	void run(const sdbus::ObjectPath &path, const Invoke &invoke);
	/* by value: the message may be the one inside the result that is moved out */
	void finish(Outcome outcome, std::string error = {});

	sdbus::IConnection &bus_;
	std::string locale_;
	bool background_;
	std::function<void()> changed_;
	std::unique_ptr<sdbus::IProxy> daemon_;
	std::vector<sdbus::Slot> matches_;
	std::shared_ptr<Transaction> current_, last_;
};

}
