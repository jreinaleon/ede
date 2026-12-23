// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-disks asks udisks2 to do. Every call is asynchronous: the answer arrives while the
// connection is processed (the FLTK loop in the program). No user texts here.

#ifndef EDE_DISKS_OPS_H
#define EDE_DISKS_OPS_H

#include "model.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace disks {

inline constexpr const char *SERVICE = "org.freedesktop.UDisks2";
inline constexpr const char *ROOT = "/org/freedesktop/UDisks2";

struct Error {
	std::string name;     // D-Bus error name, or one of ours below
	std::string message;  // what udisks said
};
// ours: the file system has errors, so it was not resized
inline constexpr const char *ERROR_INCONSISTENT = "org.equinoxproject.Disks.Inconsistent";

using Done = std::function<void(std::optional<Error>)>;

struct Format {
	std::string type;        // ext4, vfat...; "" for a partition without file system
	std::string label;
	std::string passphrase;  // not empty: encrypted with LUKS
	bool wipe = false;       // overwrite the old data with zeros first
};

// which file systems can be made, checked, repaired and resized here
struct Filesystem {
	std::string type;
	bool format = false, check = false, repair = false, grow = false, shrink = false;
};

// one row of the drive's health report
struct Attribute {
	std::string name, value, worst, threshold, raw;
	bool failing = false;
};

// calls \p then after some seconds, without blocking the caller's event loop
using Later = std::function<void(double seconds, std::function<void()> then)>;

class Client {
public:
	Client(sdbus::IConnection &connection, Later later);

	void objects(std::function<void(std::optional<Error>, const Objects &)> reply);
	// asks udisks about each of the types it knows
	void filesystems(std::function<void(const std::vector<Filesystem> &)> reply);

	void mount(const std::string &block, Done done);
	void unmount(const std::string &block, Done done);
	void unlock(const std::string &block, const std::string &passphrase, Done done);
	void lock(const std::string &block, Done done);
	void swap_on(const std::string &block, Done done);
	void swap_off(const std::string &block, Done done);
	void set_label(const std::string &block, const std::string &label, Done done);
	void check(const std::string &block, std::function<void(std::optional<Error>, bool clean)> reply);
	void repair(const std::string &block, std::function<void(std::optional<Error>, bool repaired)> reply);

	// writes a file system on a block device
	void format(const std::string &block, const Format &format, Done done);
	// a new, empty partition table: "gpt" or "dos"
	void new_table(const std::string &block, const std::string &type, Done done);
	void create_partition(const std::string &table, std::uint64_t offset, std::uint64_t size,
	                      bool logical, bool dos, const Format &format, Done done);
	void delete_partition(const std::string &block, Done done);
	// an unmounted file system and its partition, in the order that keeps the data
	void resize(const std::string &block, const std::string &type, std::uint64_t from, std::uint64_t to,
	            Done done);

	void eject(const std::string &drive, Done done);
	void power_off(const std::string &drive, Done done);

	void smart_update(const std::string &drive, SmartKind kind, Done done);
	void smart_attributes(const std::string &drive, SmartKind kind,
	                      std::function<void(std::optional<Error>, const std::vector<Attribute> &)> reply);
	void selftest(const std::string &drive, SmartKind kind, const std::string &type, Done done);
	void selftest_abort(const std::string &drive, SmartKind kind, Done done);

	void cancel_job(const std::string &job, Done done);

private:
	sdbus::IProxy &proxy(const std::string &path);
	template <typename... Args>
	void call(const std::string &path, const char *interface, const char *method, Done done, Args &&...args);
	void probe(const std::shared_ptr<std::vector<Filesystem>> &list, std::size_t at, int step,
	           std::function<void(const std::vector<Filesystem> &)> reply);

	void when_back(const std::string &block, int tries, std::function<void()> then);

	sdbus::IConnection &connection_;
	Later later_;
	std::map<std::string, std::unique_ptr<sdbus::IProxy>> proxies_;
};

}  // namespace disks
#endif
