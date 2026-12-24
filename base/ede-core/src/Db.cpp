/*
 * EDE configuration database (SQLite)
 * Copyright (c) 2026 EDE authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <edelib/Nls.h>
#include <edelib/Db.h>

#include <sqlite3.h>
#include <fnmatch.h>
#include <charconv>
#include <sys/stat.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <limits>

#include "DbSchema.h"

#ifndef EDE_PACKAGE_DB
#define EDE_PACKAGE_DB "/usr/share/ede/ede.db"
#endif

namespace edelib {

namespace {

// Version of the schema in data/schema.sql (PRAGMA user_version).
constexpr int SCHEMA_VERSION = 1;
// Safeguard: how long to wait for another process holding the user's database.
constexpr int BUSY_TIMEOUT_MS = 2000;

struct StmtDeleter {
	void operator()(sqlite3_stmt* s) const { sqlite3_finalize(s); }
};
using Stmt = std::unique_ptr<sqlite3_stmt, StmtDeleter>;

// Percent-encode what has a meaning in a SQLite URI, so any path is a path.
std::string uri_for(const std::string& path, const char* query) {
	static const char hex[] = "0123456789ABCDEF";
	std::string out = "file:";
	for(unsigned char c : path) {
		if(c == '%' || c == '?' || c == '#' || c < 0x20 || c == 0x7f) {
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		} else {
			out += static_cast<char>(c);
		}
	}
	out += query;
	return out;
}

bool file_exists(const std::string& path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// mkdir -p for the parent directory of a file, mode 0700 (the database is private).
bool make_parent_dirs(const std::string& file) {
	size_t slash = file.rfind('/');
	if(slash == std::string::npos || slash == 0)
		return true;
	std::string dir = file.substr(0, slash);
	for(size_t i = 1; i <= dir.size(); i++) {
		if(i == dir.size() || dir[i] == '/') {
			std::string part = dir.substr(0, i);
			if(mkdir(part.c_str(), 0700) != 0 && errno != EEXIST)
				return false;
		}
	}
	return true;
}

}

struct Db::Impl {
	sqlite3* h = nullptr;
	bool writable = false;
	bool has_package = false;
	mutable std::string err;

	~Impl() { shut(); }

	void shut() {
		if(h) {
			sqlite3_close(h);
			h = nullptr;
		}
		has_package = false;
		writable = false;
	}

	bool fail(const char* what) const {
		err = what;
		if(h) {
			err += ": ";
			err += sqlite3_errmsg(h);
		}
		return false;
	}

	bool run(const char* sql) const {
		char* msg = nullptr;
		if(sqlite3_exec(h, sql, nullptr, nullptr, &msg) != SQLITE_OK) {
			err = msg ? msg : _("SQL error");
			sqlite3_free(msg);
			return false;
		}
		return true;
	}

	Stmt prepare(const char* sql) const {
		sqlite3_stmt* s = nullptr;
		if(sqlite3_prepare_v3(h, sql, -1, 0, &s, nullptr) != SQLITE_OK) {
			fail("prepare");
			return nullptr;
		}
		return Stmt(s);
	}

	bool bind_text(sqlite3_stmt* s, int idx, std::string_view v) const {
		if(v.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
			return fail(_("value too long"));
		// an empty string_view may carry a null pointer, which SQLite would bind as NULL
		const char* data = v.empty() ? "" : v.data();
		// SQLITE_TRANSIENT: SQLite copies the bytes (the view may die first)
		if(sqlite3_bind_text(s, idx, data, static_cast<int>(v.size()), SQLITE_TRANSIENT) != SQLITE_OK)
			return fail("bind");
		return true;
	}

	// One statement with up to three text parameters, run to completion.
	bool exec_params(const char* sql, std::string_view a, std::string_view b = {}, std::string_view c = {}, int n = 1) const {
		Stmt s = prepare(sql);
		if(!s) return false;
		std::string_view v[3] = {a, b, c};
		for(int i = 0; i < n; i++)
			if(!bind_text(s.get(), i + 1, v[i])) return false;
		int rc = sqlite3_step(s.get());
		if(rc != SQLITE_DONE && rc != SQLITE_ROW)
			return fail("step");
		return true;
	}

	int version_of(const char* schema) const {
		std::string sql = std::string("PRAGMA ") + schema + ".user_version";
		Stmt s = prepare(sql.c_str());
		if(!s || sqlite3_step(s.get()) != SQLITE_ROW) return -1;
		return sqlite3_column_int(s.get(), 0);
	}

	bool main_is_empty() const {
		Stmt s = prepare("SELECT count(*) FROM main.sqlite_master");
		return s && sqlite3_step(s.get()) == SQLITE_ROW && sqlite3_column_int(s.get(), 0) == 0;
	}

	bool need_writable() const {
		if(!writable) {
			err = _("the database was opened read only");
			return false;
		}
		return true;
	}

	bool open(const std::string& package, const std::string& user, bool wr);
};

bool Db::Impl::open(const std::string& package, const std::string& user, bool wr) {
	shut();
	err.clear();

	int flags = SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_URI;
	std::string target = user;
	bool in_memory = false;
	if(user.empty() || (!wr && !file_exists(user))) {
		// nothing from the user yet: an empty private database in memory
		target = ":memory:";
		in_memory = true;
		flags |= SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
	} else if(wr) {
		if(!make_parent_dirs(user)) {
			err = _("cannot create the directory of ") + user;
			return false;
		}
		flags |= SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
		target = uri_for(user, "");
	} else {
		flags |= SQLITE_OPEN_READONLY;
		target = uri_for(user, "");
	}

	if(sqlite3_open_v2(target.c_str(), &h, flags, nullptr) != SQLITE_OK) {
		fail("open");
		shut();
		return false;
	}
	writable = wr && !in_memory;

	// The files are not fully trusted: no triggers, no unsafe schema functions, defensive mode.
	sqlite3_db_config(h, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
	sqlite3_db_config(h, SQLITE_DBCONFIG_ENABLE_TRIGGER, 0, nullptr);
	sqlite3_db_config(h, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
	sqlite3_busy_timeout(h, BUSY_TIMEOUT_MS);

	bool ok = true;
	if(main_is_empty()) {
		// a new (or in-memory) user database gets the schema; a read only one cannot be empty
		ok = (writable || in_memory) ? run(EDELIB_DB_SCHEMA_SQL) : (err = _("empty database"), false);
	}
	if(ok) {
		int v = version_of("main");
		if(v != SCHEMA_VERSION) {
			err = _("unsupported schema version in ") + user;
			ok = false;
		}
	}

	if(ok && !package.empty()) {
		Stmt s = prepare("ATTACH DATABASE ?1 AS pkg");
		ok = s && bind_text(s.get(), 1, uri_for(package, "?mode=ro")) && sqlite3_step(s.get()) == SQLITE_DONE;
		if(!ok)
			fail(_("cannot open the package database"));
		else {
			has_package = true;
			if(version_of("pkg") != SCHEMA_VERSION) {
				err = _("unsupported schema version in ") + package;
				ok = false;
			}
		}
	}

	// What the programs read: the user's rows first, then the package's that they do not cover.
	if(ok) {
		std::string views =
			"CREATE TEMP VIEW v_settings AS SELECT key, value FROM main.settings";
		if(has_package)
			views += " UNION ALL SELECT key, value FROM pkg.settings"
			         " WHERE key NOT IN (SELECT key FROM main.settings)";
		views += "; CREATE TEMP VIEW v_bindings AS SELECT combo, action, arg FROM main.bindings WHERE action <> ''";
		if(has_package)
			views += " UNION ALL SELECT combo, action, arg FROM pkg.bindings"
			         " WHERE combo NOT IN (SELECT combo FROM main.bindings)";
		views += ";";
		ok = run(views.c_str());
	}

	if(!ok) {
		std::string keep = err;
		shut();
		err = keep;
	}
	return ok;
}

Db::Db() : impl_(std::make_unique<Impl>()) { }
Db::~Db() = default;
Db::Db(Db&&) noexcept = default;
Db& Db::operator=(Db&&) noexcept = default;

std::string Db::package_path() { return EDE_PACKAGE_DB; }

std::string Db::user_path() {
	const char* xdg = getenv("XDG_CONFIG_HOME");
	if(xdg && xdg[0] == '/')
		return std::string(xdg) + "/ede/ede.db";
	const char* home = getenv("HOME");
	if(home && home[0] == '/')
		return std::string(home) + "/.config/ede/ede.db";
	return std::string();
}

bool Db::open(const std::string& package, const std::string& user, bool writable) {
	return impl_->open(package, user, writable);
}

bool Db::open_default(bool writable) {
	// a build tree or a test has no package database: only what the user set
	std::string package = package_path();
	if(!file_exists(package)) package.clear();
	return impl_->open(package, user_path(), writable);
}

void Db::close() { impl_->shut(); }
bool Db::is_open() const { return impl_->h != nullptr; }
const std::string& Db::error() const { return impl_->err; }

std::optional<std::string> Db::get(std::string_view key) const {
	if(!impl_->h) return std::nullopt;
	Stmt s = impl_->prepare("SELECT value FROM temp.v_settings WHERE key = ?1");
	if(!s || !impl_->bind_text(s.get(), 1, key)) return std::nullopt;
	if(sqlite3_step(s.get()) != SQLITE_ROW) return std::nullopt;
	const unsigned char* t = sqlite3_column_text(s.get(), 0);
	int n = sqlite3_column_bytes(s.get(), 0);
	if(!t || n < 0) return std::nullopt;
	return std::string(reinterpret_cast<const char*>(t), static_cast<size_t>(n));
}

std::string Db::get(std::string_view key, std::string_view fallback) const {
	std::optional<std::string> v = get(key);
	return v ? *v : std::string(fallback);
}

long Db::get_long(std::string_view key, long fallback) const {
	std::optional<std::string> v = get(key);
	if(!v || v->empty()) return fallback;
	errno = 0;
	char* end = nullptr;
	long n = strtol(v->c_str(), &end, 10);
	if(errno != 0 || *end != '\0') return fallback;
	return n;
}

std::vector<std::pair<std::string, std::string>> Db::list(std::string_view prefix) const {
	std::vector<std::pair<std::string, std::string>> out;
	if(!impl_->h) return out;
	Stmt s = impl_->prepare("SELECT key, value FROM temp.v_settings"
	                        " WHERE substr(key, 1, length(?1)) = ?1 ORDER BY key");
	if(!s || !impl_->bind_text(s.get(), 1, prefix)) return out;
	while(sqlite3_step(s.get()) == SQLITE_ROW) {
		const unsigned char* k = sqlite3_column_text(s.get(), 0);
		const unsigned char* v = sqlite3_column_text(s.get(), 1);
		if(!k || !v) continue;
		out.emplace_back(std::string(reinterpret_cast<const char*>(k), static_cast<size_t>(sqlite3_column_bytes(s.get(), 0))),
		                 std::string(reinterpret_cast<const char*>(v), static_cast<size_t>(sqlite3_column_bytes(s.get(), 1))));
	}
	return out;
}

std::vector<Db::KeyRule> Db::key_rules() const {
	std::vector<KeyRule> out;
	if(!impl_->h || !impl_->has_package) return out;
	// a package database without the table (made by hand) has no rules
	Stmt s = impl_->prepare("SELECT name, type, min, max, choices, description FROM pkg.keys ORDER BY name");
	if(!s) return out;
	auto text = [&](int col) {
		const unsigned char* t = sqlite3_column_text(s.get(), col);
		return t ? std::string(reinterpret_cast<const char*>(t), static_cast<size_t>(sqlite3_column_bytes(s.get(), col))) : std::string();
	};
	auto number = [&](int col) -> std::optional<double> {
		if(sqlite3_column_type(s.get(), col) == SQLITE_NULL) return std::nullopt;
		return sqlite3_column_double(s.get(), col);
	};
	while(sqlite3_step(s.get()) == SQLITE_ROW)
		out.push_back(KeyRule{text(0), text(1), number(2), number(3), text(4), text(5)});
	return out;
}

std::optional<Db::KeyRule> Db::key_rule(std::string_view key) const {
	std::vector<KeyRule> rules = key_rules();
	for(const KeyRule& r : rules)
		if(r.name == key) return r;
	const std::string name(key);
	for(const KeyRule& r : rules)
		if(fnmatch(r.name.c_str(), name.c_str(), 0) == 0) return r;
	return std::nullopt;
}

namespace {

// digits with an optional sign and, if asked, one decimal point; independent of the locale
bool number_of(std::string_view v, bool decimals, double& out) {
	std::string_view digits = v;
	if(!digits.empty() && digits[0] == '-') digits.remove_prefix(1);
	if(digits.empty() || digits.front() == '.' || digits.back() == '.') return false;
	int points = 0;
	for(char c : digits) {
		if(c == '.') points++;
		else if(c < '0' || c > '9') return false;
	}
	if(points > (decimals ? 1 : 0)) return false;
	auto r = std::from_chars(v.data(), v.data() + v.size(), out);
	return r.ec == std::errc() && r.ptr == v.data() + v.size();
}

// WIDTHxHEIGHT[@HZ] with sep1 'x' and sep2 '@', or X,Y
bool is_mode(std::string_view v) {
	const size_t x = v.find('x'), at = v.find('@');
	if(x == std::string_view::npos || (at != std::string_view::npos && at < x)) return false;
	double n = 0;
	auto part = [&](std::string_view p) { return number_of(p, false, n) && n >= 1; };
	const size_t end = (at == std::string_view::npos) ? v.size() : at;
	return part(v.substr(0, x)) && part(v.substr(x + 1, end - x - 1)) &&
	       (at == std::string_view::npos || part(v.substr(at + 1)));
}

bool is_position(std::string_view v) {
	const size_t comma = v.find(',');
	double n = 0;
	return comma != std::string_view::npos && number_of(v.substr(0, comma), false, n) &&
	       number_of(v.substr(comma + 1), false, n);
}

}

std::string Db::value_error(const KeyRule& rule, std::string_view value) {
	if(value.size() > 1024) return _("value too long");
	for(unsigned char c : value)
		if(c < 0x20 || c == 0x7f) return _("control characters are not allowed");

	if(rule.type == "bool")
		return (value == "0" || value == "1") ? "" : _("use 0 or 1");
	if(rule.type == "int" || rule.type == "real") {
		double n = 0;
		if(!number_of(value, rule.type == "real", n))
			return rule.type == "int" ? _("not a whole number") : _("not a number");
		if((rule.min && n < *rule.min) || (rule.max && n > *rule.max))
			return _("out of range");
		return "";
	}
	if(rule.type == "enum") {
		std::string_view rest = rule.choices;
		while(!rest.empty()) {
			const size_t bar = rest.find('|');
			if(rest.substr(0, bar) == value) return "";
			rest.remove_prefix(bar == std::string_view::npos ? rest.size() : bar + 1);
		}
		return _("not one of the choices");
	}
	if(rule.type == "color") {
		const bool ok = value.size() == 7 && value[0] == '#' &&
		                value.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string_view::npos;
		return ok ? "" : _("use #rrggbb");
	}
	if(rule.type == "mode")
		return (value == "preferred" || is_mode(value)) ? "" : _("use WIDTHxHEIGHT[@HZ] or preferred");
	if(rule.type == "position")
		return (value == "auto" || is_position(value)) ? "" : _("use X,Y or auto");
	if(rule.type == "text" || rule.type == "name") {
		if(rule.max && static_cast<double>(value.size()) > *rule.max) return _("value too long");
		if(rule.type == "name" && (value.find_first_of("/\\") != std::string_view::npos || value == "." || value == ".."))
			return _("a name cannot have a slash");
		return "";
	}
	return _("unknown type");
}

bool Db::set(std::string_view key, std::string_view value) {
	if(!impl_->h) { impl_->err = _("not open"); return false; }
	if(!impl_->need_writable()) return false;
	return impl_->exec_params("INSERT INTO main.settings (key, value) VALUES (?1, ?2)"
	                          " ON CONFLICT (key) DO UPDATE SET value = excluded.value", key, value, {}, 2);
}

bool Db::unset(std::string_view key) {
	if(!impl_->h) { impl_->err = _("not open"); return false; }
	if(!impl_->need_writable()) return false;
	return impl_->exec_params("DELETE FROM main.settings WHERE key = ?1", key);
}

std::vector<Db::Binding> Db::bindings() const {
	std::vector<Binding> out;
	if(!impl_->h) return out;
	Stmt s = impl_->prepare("SELECT combo, action, arg FROM temp.v_bindings ORDER BY combo");
	if(!s) return out;
	auto text = [&](int col) {
		const unsigned char* t = sqlite3_column_text(s.get(), col);
		return t ? std::string(reinterpret_cast<const char*>(t), static_cast<size_t>(sqlite3_column_bytes(s.get(), col))) : std::string();
	};
	while(sqlite3_step(s.get()) == SQLITE_ROW)
		out.push_back(Binding{text(0), text(1), text(2)});
	return out;
}

bool Db::bind(std::string_view combo, std::string_view action, std::string_view arg) {
	if(!impl_->h) { impl_->err = _("not open"); return false; }
	if(!impl_->need_writable()) return false;
	if(action.empty()) { impl_->err = _("empty action: use unbind()"); return false; }
	return impl_->exec_params("INSERT INTO main.bindings (combo, action, arg) VALUES (?1, ?2, ?3)"
	                          " ON CONFLICT (combo) DO UPDATE SET action = excluded.action, arg = excluded.arg",
	                          combo, action, arg, 3);
}

bool Db::unbind(std::string_view combo) {
	if(!impl_->h) { impl_->err = _("not open"); return false; }
	if(!impl_->need_writable()) return false;
	if(!impl_->run("SAVEPOINT unbind")) return false;
	bool ok = impl_->exec_params("DELETE FROM main.bindings WHERE combo = ?1", combo);
	if(ok && impl_->has_package)
		ok = impl_->exec_params("INSERT INTO main.bindings (combo, action, arg)"
		                        " SELECT combo, '', '' FROM pkg.bindings WHERE combo = ?1", combo);
	if(!ok) {
		std::string keep = impl_->err;
		impl_->run("ROLLBACK TO unbind");
		impl_->run("RELEASE unbind");
		impl_->err = keep;
		return false;
	}
	return impl_->run("RELEASE unbind");
}

bool Db::exec_script(const std::string& sql) {
	if(!impl_->h) { impl_->err = _("not open"); return false; }
	if(!impl_->need_writable()) return false;
	return impl_->run(sql.c_str());
}

}
