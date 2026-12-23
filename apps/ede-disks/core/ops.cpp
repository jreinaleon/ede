// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ops.h"

#include <chrono>
#include <cinttypes>
#include <cstdio>

#define UD "org.freedesktop.UDisks2."

namespace disks {

namespace {

using Options = std::map<std::string, sdbus::Variant>;

// erasing a large disk takes many hours, and polkit may wait for a password
constexpr auto LONG = std::chrono::hours(48);
constexpr auto SHORT = std::chrono::seconds(30);

constexpr const char *BLOCK = UD "Block";
constexpr const char *FILESYSTEM = UD "Filesystem";
constexpr const char *ENCRYPTED = UD "Encrypted";
constexpr const char *SWAP = UD "Swapspace";
constexpr const char *PARTITION = UD "Partition";
constexpr const char *TABLE = UD "PartitionTable";
constexpr const char *DRIVE = UD "Drive";
constexpr const char *MANAGER_PATH = "/org/freedesktop/UDisks2/Manager";
constexpr const char *MANAGER = UD "Manager";

// the bits of CanResize (libblockdev's BDFSResizeFlags)
constexpr std::uint64_t OFFLINE_SHRINK = 2, OFFLINE_GROW = 4;

std::optional<Error> convert(const std::optional<sdbus::Error> &e) {
	if (!e) return std::nullopt;
	return Error{e->getName(), e->getMessage()};
}

const char *smart_interface(SmartKind kind) {
	return kind == SmartKind::Nvme ? UD "NVMe.Controller" : UD "Drive.Ata";
}

Options format_options(const Format &f) {
	Options o;
	if (!f.label.empty()) o["label"] = sdbus::Variant{f.label};
	if (!f.passphrase.empty()) {
		o["encrypt.passphrase"] = sdbus::Variant{f.passphrase};
		o["encrypt.type"] = sdbus::Variant{std::string("luks2")};
	}
	if (f.wipe) o["erase"] = sdbus::Variant{std::string("zero")};
	// file systems with owners would otherwise belong to root alone
	if (f.type.starts_with("ext") || f.type == "xfs" || f.type == "btrfs" || f.type == "f2fs")
		o["take-ownership"] = sdbus::Variant{true};
	o["update-partition-type"] = sdbus::Variant{true};
	return o;
}

std::string number(std::int64_t v) {
	char text[32];
	std::snprintf(text, sizeof(text), "%" PRId64, v);
	return text;
}

}  // namespace

Client::Client(sdbus::IConnection &connection, Later later) : connection_(connection), later_(std::move(later)) {}

// resizing a partition can take it away for a moment: wait until udisks has it again
void Client::when_back(const std::string &block, int tries, std::function<void()> then) {
	auto again = [this, block, tries, then] {
		later_(0.5, [this, block, tries, then] { when_back(block, tries - 1, then); });
	};
	try {
		proxy(block).callMethodAsync("Get").onInterface("org.freedesktop.DBus.Properties").withTimeout(SHORT)
		    .withArguments(std::string(FILESYSTEM), std::string("Size"))
		    .uponReplyInvoke([tries, again, then](std::optional<sdbus::Error> error, const sdbus::Variant &) {
			    // the last try goes on, so that the step itself says what is wrong
			    if (error && tries > 0) again();
			    else then();
		    });
	} catch (const sdbus::Error &) {
		then();
	}
}

sdbus::IProxy &Client::proxy(const std::string &path) {
	auto &p = proxies_[path];
	if (!p)
		p = sdbus::createProxy(connection_, sdbus::ServiceName{SERVICE}, sdbus::ObjectPath{path});
	return *p;
}

template <typename... Args>
void Client::call(const std::string &path, const char *interface, const char *method, Done done, Args &&...args) {
	try {
		proxy(path).callMethodAsync(method).onInterface(interface).withTimeout(LONG)
		    .withArguments(std::forward<Args>(args)...)
		    .uponReplyInvoke([done](std::optional<sdbus::Error> error) { done(convert(error)); });
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()});
	}
}

void Client::objects(std::function<void(std::optional<Error>, const Objects &)> reply) {
	try {
		proxy(ROOT).callMethodAsync("GetManagedObjects").onInterface("org.freedesktop.DBus.ObjectManager")
		    .withTimeout(SHORT)
		    .uponReplyInvoke([reply](std::optional<sdbus::Error> error, const Objects &objects) {
			    reply(convert(error), objects);
		    });
	} catch (const sdbus::Error &e) {
		reply(Error{e.getName(), e.getMessage()}, Objects{});
	}
}

void Client::filesystems(std::function<void(const std::vector<Filesystem> &)> reply) {
	auto list = std::make_shared<std::vector<Filesystem>>();
	for (const char *type : {"ext4", "btrfs", "xfs", "f2fs", "ext3", "ext2", "vfat", "exfat", "ntfs", "swap"})
		list->push_back({type});
	probe(list, 0, 0, std::move(reply));
}

// one question at a time: CanFormat, CanCheck, CanRepair and CanResize of each type
void Client::probe(const std::shared_ptr<std::vector<Filesystem>> &list, std::size_t at, int step,
                   std::function<void(const std::vector<Filesystem> &)> reply) {
	if (step == 4) {
		step = 0;
		at++;
	}
	if (at >= list->size()) {
		reply(*list);
		return;
	}
	const char *methods[] = {"CanFormat", "CanCheck", "CanRepair", "CanResize"};
	const std::string type = (*list)[at].type;
	auto next = [this, list, at, step, reply] { probe(list, at, step + 1, reply); };
	try {
		auto request = proxy(MANAGER_PATH).callMethodAsync(methods[step]).onInterface(MANAGER)
		                   .withTimeout(SHORT).withArguments(type);
		if (step == 3) {
			request.uponReplyInvoke([list, at, next](std::optional<sdbus::Error> error,
			                                         const sdbus::Struct<bool, std::uint64_t, std::string> &r) {
				if (!error && std::get<0>(r)) {
					(*list)[at].grow = std::get<1>(r) & OFFLINE_GROW;
					(*list)[at].shrink = std::get<1>(r) & OFFLINE_SHRINK;
				}
				next();
			});
		} else {
			request.uponReplyInvoke([list, at, step, next](std::optional<sdbus::Error> error,
			                                               const sdbus::Struct<bool, std::string> &r) {
				const bool yes = !error && std::get<0>(r);
				if (step == 0) (*list)[at].format = yes;
				else if (step == 1) (*list)[at].check = yes;
				else (*list)[at].repair = yes;
				next();
			});
		}
	} catch (const sdbus::Error &) {
		next();
	}
}

void Client::mount(const std::string &block, Done done) {
	try {
		proxy(block).callMethodAsync("Mount").onInterface(FILESYSTEM).withTimeout(LONG).withArguments(Options{})
		    .uponReplyInvoke([done](std::optional<sdbus::Error> error, const std::string &) { done(convert(error)); });
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()});
	}
}

void Client::unmount(const std::string &block, Done done) {
	call(block, FILESYSTEM, "Unmount", std::move(done), Options{});
}

void Client::unlock(const std::string &block, const std::string &passphrase, Done done) {
	try {
		proxy(block).callMethodAsync("Unlock").onInterface(ENCRYPTED).withTimeout(LONG)
		    .withArguments(passphrase, Options{})
		    .uponReplyInvoke([done](std::optional<sdbus::Error> error, const sdbus::ObjectPath &) {
			    done(convert(error));
		    });
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()});
	}
}

void Client::lock(const std::string &block, Done done) {
	call(block, ENCRYPTED, "Lock", std::move(done), Options{});
}

void Client::swap_on(const std::string &block, Done done) {
	call(block, SWAP, "Start", std::move(done), Options{});
}

void Client::swap_off(const std::string &block, Done done) {
	call(block, SWAP, "Stop", std::move(done), Options{});
}

void Client::set_label(const std::string &block, const std::string &label, Done done) {
	call(block, FILESYSTEM, "SetLabel", std::move(done), label, Options{});
}

void Client::check(const std::string &block, std::function<void(std::optional<Error>, bool)> reply) {
	try {
		proxy(block).callMethodAsync("Check").onInterface(FILESYSTEM).withTimeout(LONG).withArguments(Options{})
		    .uponReplyInvoke([reply](std::optional<sdbus::Error> error, const bool &clean) {
			    reply(convert(error), clean);
		    });
	} catch (const sdbus::Error &e) {
		reply(Error{e.getName(), e.getMessage()}, false);
	}
}

void Client::repair(const std::string &block, std::function<void(std::optional<Error>, bool)> reply) {
	try {
		proxy(block).callMethodAsync("Repair").onInterface(FILESYSTEM).withTimeout(LONG).withArguments(Options{})
		    .uponReplyInvoke([reply](std::optional<sdbus::Error> error, const bool &repaired) {
			    reply(convert(error), repaired);
		    });
	} catch (const sdbus::Error &e) {
		reply(Error{e.getName(), e.getMessage()}, false);
	}
}

void Client::format(const std::string &block, const Format &f, Done done) {
	call(block, BLOCK, "Format", std::move(done), f.type, format_options(f));
}

void Client::new_table(const std::string &block, const std::string &type, Done done) {
	call(block, BLOCK, "Format", std::move(done), type, Options{});
}

void Client::create_partition(const std::string &table, std::uint64_t offset, std::uint64_t size, bool logical,
                              bool dos, const Format &f, Done done) {
	Options options;
	if (dos) options["partition-type"] = sdbus::Variant{std::string(logical ? "logical" : "primary")};
	const std::string none;
	try {
		auto reply = [done](std::optional<sdbus::Error> error, const sdbus::ObjectPath &) { done(convert(error)); };
		if (f.type.empty())
			proxy(table).callMethodAsync("CreatePartition").onInterface(TABLE).withTimeout(LONG)
			    .withArguments(offset, size, none, none, options).uponReplyInvoke(reply);
		else
			proxy(table).callMethodAsync("CreatePartitionAndFormat").onInterface(TABLE).withTimeout(LONG)
			    .withArguments(offset, size, none, none, options, f.type, format_options(f)).uponReplyInvoke(reply);
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()});
	}
}

void Client::delete_partition(const std::string &block, Done done) {
	call(block, PARTITION, "Delete", std::move(done), Options{});
}

void Client::resize(const std::string &block, const std::string &type, std::uint64_t from, std::uint64_t to,
                    Done done) {
	// a step that fails ends the sequence with its error
	auto then = [done](std::function<void()> next) -> Done {
		return [done, next](std::optional<Error> e) {
			if (e) done(std::move(e));
			else next();
		};
	};
	const bool ext = type.starts_with("ext");
	auto checked = [this, block, ext, done](std::function<void()> next) {
		auto reply = [done, next](std::optional<Error> e, bool clean) {
			if (e) done(std::move(e));
			else if (!clean) done(Error{ERROR_INCONSISTENT, {}});
			else next();
		};
		// resize2fs wants a full check that is written down, which only the safe repair does
		when_back(block, 30, [this, block, ext, reply] {
			if (ext) repair(block, reply);
			else check(block, reply);
		});
	};
	// Checked first, while the file system still fills its partition
	if (to < from) {
		// the file system first: the partition must never be smaller than it
		checked([this, block, to, done, then] {
			call(block, FILESYSTEM, "Resize", then([this, block, to, done] {
				call(block, PARTITION, "Resize", done, to, Options{});
			}), to, Options{});
		});
	} else {
		checked([this, block, to, done, then] {
			call(block, PARTITION, "Resize", then([this, block, done] {
				when_back(block, 30, [this, block, done] {
					call(block, FILESYSTEM, "Resize", done, std::uint64_t(0), Options{});
				});
			}), to, Options{});
		});
	}
}

void Client::eject(const std::string &drive, Done done) {
	call(drive, DRIVE, "Eject", std::move(done), Options{});
}

void Client::power_off(const std::string &drive, Done done) {
	call(drive, DRIVE, "PowerOff", std::move(done), Options{});
}

void Client::smart_update(const std::string &drive, SmartKind kind, Done done) {
	call(drive, smart_interface(kind), "SmartUpdate", std::move(done), Options{});
}

void Client::smart_attributes(const std::string &drive, SmartKind kind,
                              std::function<void(std::optional<Error>, const std::vector<Attribute> &)> reply) {
	try {
		auto request = proxy(drive).callMethodAsync("SmartGetAttributes").onInterface(smart_interface(kind))
		                   .withTimeout(SHORT).withArguments(Options{});
		if (kind == SmartKind::Nvme) {
			request.uponReplyInvoke([reply](std::optional<sdbus::Error> error, const Options &values) {
				std::vector<Attribute> out;
				for (const auto &[name, v] : values) {
					Attribute a;
					a.name = printable(name);
					if (v.containsValueOfType<std::uint8_t>()) a.raw = number(v.get<std::uint8_t>());
					else if (v.containsValueOfType<std::uint16_t>()) a.raw = number(v.get<std::uint16_t>());
					else if (v.containsValueOfType<std::int32_t>()) a.raw = number(v.get<std::int32_t>());
					else if (v.containsValueOfType<std::uint32_t>()) a.raw = number(v.get<std::uint32_t>());
					else if (v.containsValueOfType<std::uint64_t>())
						a.raw = number(static_cast<std::int64_t>(v.get<std::uint64_t>()));
					else continue;  // lists of temperature sensors
					out.push_back(std::move(a));
				}
				reply(convert(error), out);
			});
			return;
		}
		using Row = sdbus::Struct<std::uint8_t, std::string, std::uint16_t, std::int32_t, std::int32_t,
		                          std::int32_t, std::int64_t, std::int32_t, Options>;
		request.uponReplyInvoke([reply](std::optional<sdbus::Error> error, const std::vector<Row> &rows) {
			std::vector<Attribute> out;
			for (const Row &r : rows) {
				Attribute a;
				a.name = printable(std::get<1>(r));
				const std::int32_t value = std::get<3>(r), worst = std::get<4>(r), threshold = std::get<5>(r);
				if (value >= 0) a.value = number(value);
				if (worst >= 0) a.worst = number(worst);
				if (threshold >= 0) a.threshold = number(threshold);
				a.failing = value >= 0 && threshold > 0 && value <= threshold;
				const std::int64_t raw = std::get<6>(r);
				switch (std::get<7>(r)) {  // the unit
					case 2: a.raw = number(raw / 3600000) + " h"; break;            // milliseconds
					case 3: a.raw = number(raw); break;                           // sectors
					case 4: a.raw = number((raw - 273150) / 1000) + " °C"; break;   // millikelvin
					default: a.raw = number(raw); break;
				}
				out.push_back(std::move(a));
			}
			reply(convert(error), out);
		});
	} catch (const sdbus::Error &e) {
		reply(Error{e.getName(), e.getMessage()}, {});
	}
}

void Client::selftest(const std::string &drive, SmartKind kind, const std::string &type, Done done) {
	call(drive, smart_interface(kind), "SmartSelftestStart", std::move(done), type, Options{});
}

void Client::selftest_abort(const std::string &drive, SmartKind kind, Done done) {
	call(drive, smart_interface(kind), "SmartSelftestAbort", std::move(done), Options{});
}

void Client::cancel_job(const std::string &job, Done done) {
	call(job, UD "Job", "Cancel", std::move(done), Options{});
}

}  // namespace disks
