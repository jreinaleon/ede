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

#ifndef __EDELIB_DB_H__
#define __EDELIB_DB_H__

#include "edelib-global.h"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace edelib {

/**
 * \class Db
 * \brief EDE configuration: the package defaults plus the user's changes.
 *
 * Two SQLite databases are seen as one (section 3 of ede/docs/08-compositor.md):
 * the package database (read only, made at build time) and the user's one, which
 * holds only what the user changed and wins over the package. Only this class
 * talks to SQLite; programs never see it. There is no .conf import.
 *
 * Not thread safe: use one object per thread. Every call reports failure through
 * its return value and error().
 */
class EDELIB_API Db {
public:
	struct Binding {
		std::string combo;
		std::string action;
		std::string arg;
	};

	/** What the package database says about a key (table \c keys, data/keys.sql). */
	struct KeyRule {
		std::string name;    /**< the key, or a shell pattern for a family of keys */
		std::string type;    /**< bool, int, real, enum, color, text, name, mode or position */
		std::optional<double> min, max;
		std::string choices; /**< for enum, separated by '|' */
		std::string description;
	};

	/** Why \p value breaks \p rule; empty if it does not. */
	static std::string value_error(const KeyRule& rule, std::string_view value);

	Db();
	~Db();
	Db(Db&&) noexcept;
	Db& operator=(Db&&) noexcept;
	Db(const Db&) = delete;
	Db& operator=(const Db&) = delete;

	/** Path of the package database (PREFIX/share/ede/ede.db). */
	static std::string package_path();
	/** Path of the user's database ($XDG_CONFIG_HOME/ede/ede.db); empty without HOME. */
	static std::string user_path();

	/**
	 * Open both databases. \p package may be empty (no defaults). A missing user
	 * database reads as empty; with \p writable it is created, with its directory,
	 * at the first open. The schema version of both must be the one this library knows.
	 */
	bool open(const std::string& package, const std::string& user, bool writable = false);
	/** open() with the two paths above; a package database that is not installed is left out. */
	bool open_default(bool writable = false);
	void close();
	bool is_open() const;

	/** Message of the last failure. */
	const std::string& error() const;

	/** Value of \p key (the user's, else the package's). */
	std::optional<std::string> get(std::string_view key) const;
	std::string get(std::string_view key, std::string_view fallback) const;
	/** Integer value; \p fallback if missing, not a number or out of range. */
	long get_long(std::string_view key, long fallback) const;
	/** All the (key, value) pairs whose key starts with \p prefix, sorted by key. */
	std::vector<std::pair<std::string, std::string>> list(std::string_view prefix = {}) const;

	/** The rules of all the known keys, sorted by name; empty without a package database. */
	std::vector<KeyRule> key_rules() const;
	/** The rule of \p key: the one with its name, else the first pattern that matches it. */
	std::optional<KeyRule> key_rule(std::string_view key) const;

	/** Change a value in the user's database (needs \p writable). */
	bool set(std::string_view key, std::string_view value);
	/** Drop the user's value, so the package default shows again. */
	bool unset(std::string_view key);

	/** All the bindings in force (user's over package's, unbound ones left out), sorted by combo. */
	std::vector<Binding> bindings() const;
	bool bind(std::string_view combo, std::string_view action, std::string_view arg = {});
	/** Remove a binding; a package binding is hidden, not deleted. */
	bool unbind(std::string_view combo);

	/** Run SQL text on the user's database. Trusted text only (build tools and tests). */
	bool exec_script(const std::string& sql);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

}

#endif
