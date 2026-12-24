/*
 * SPDX-FileCopyrightText: 2026 Jose Reina Leon
 * SPDX-License-Identifier: LGPL-2.0-or-later
 *
 * ede-db: see and change the keys of the EDE configuration by hand. The types and limits of
 * the keys come from the table `keys` of the package database (data/keys.sql).
 */
#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <edelib/Nls.h>

#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <map>
#include <set>
#include <string>
#include <vector>

using edelib::Db;

namespace {

/* what ede-compositor-apply sends to the compositor */
constexpr const char* COMPOSITOR_PREFIXES[] = {"keyboard.", "pointer.", "touchpad.", "cursor.", "output.",
                                               "decoration.", "window.", "workspace.", "magnifier."};

struct Options {
	std::string package = Db::package_path();
	std::string user = Db::user_path();
	bool own_user = false; /* --user: not the database of the session */
	bool force = false;
};

void usage(FILE* out) {
	fputs(_("Usage: ede-db [options] command\n"
	        "\n"
	        "  list [PREFIX]    keys, values and what each one accepts (* marks your changes)\n"
	        "  get KEY          the value of a key\n"
	        "  info KEY         value, default, limits and meaning of a key\n"
	        "  set KEY VALUE    change a key (the value is checked)\n"
	        "  unset KEY        go back to the default\n"
	        "\n"
	        "  --force          set a key that EDE does not know\n"
	        "  --user FILE      another user database (nothing is sent to the compositor)\n"
	        "  --package FILE   another package database\n"), out);
}

bool for_compositor(const std::string& key) {
	for(const char* p : COMPOSITOR_PREFIXES)
		if(key.compare(0, strlen(p), p) == 0) return true;
	return false;
}

std::string number(double n) {
	char buf[32];
	snprintf(buf, sizeof(buf), "%.10g", n);
	return buf;
}

/* "int 0..200", "enum cascade|center" */
std::string accepts(const Db::KeyRule& r) {
	std::string s = r.type;
	if(!r.choices.empty()) s += " " + r.choices;
	else if(r.min && r.max) s += " " + number(*r.min) + ".." + number(*r.max);
	else if(r.max) s += " <=" + number(*r.max);
	return s;
}

/* values come from a file anyone could have written: no control characters on the terminal */
std::string shown(const std::string& v) {
	std::string out = v;
	for(char& c : out)
		if(static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = '?';
	return out;
}

bool is_pattern(const std::string& name) {
	return name.find_first_of("*?[") != std::string::npos;
}

int fail(const std::string& why) {
	fprintf(stderr, "ede-db: %s\n", why.c_str());
	return 1;
}

/* the keys that are in one database only */
std::map<std::string, std::string> only(const std::string& package, const std::string& user) {
	std::map<std::string, std::string> out;
	Db db;
	if(db.open(package, user, false))
		for(auto& [key, value] : db.list())
			out[key] = value;
	return out;
}

int list(Db& db, const Options& o, const std::string& prefix) {
	const auto mine = only("", o.user);
	std::map<std::string, std::string> values;
	for(auto& [key, value] : db.list(prefix))
		values[key] = value;
	/* the known keys that have no value are listed too */
	std::set<std::string> keys;
	for(const auto& [key, value] : values)
		keys.insert(key);
	for(const auto& r : db.key_rules())
		if(!is_pattern(r.name) && r.name.compare(0, prefix.size(), prefix) == 0)
			keys.insert(r.name);

	for(const std::string& key : keys) {
		const auto v = values.find(key);
		const auto rule = db.key_rule(key);
		printf("%c %s", mine.count(key) ? '*' : ' ', shown(key).c_str());
		if(v != values.end())
			printf(" = %s", shown(v->second).c_str());
		else
			printf(" %s", _("(not set)"));
		printf("    [%s]\n", rule ? accepts(*rule).c_str() : _("unknown key"));
	}
	return 0;
}

int info(Db& db, const Options& o, const std::string& key) {
	const auto rule = db.key_rule(key);
	const auto value = db.get(key);
	if(!rule && !value) return fail(_("unknown key"));
	const auto mine = only("", o.user);
	const auto defaults = only(o.package, "");
	const char* none = _("(not set)");

	printf("%s\n", key.c_str());
	if(rule) printf("  %s\n", dgettext("edelib", rule->description.c_str()));
	printf("  %s %s\n", _("value:"), value ? shown(*value).c_str() : none);
	const auto d = defaults.find(key);
	printf("  %s %s\n", _("default:"), d != defaults.end() ? shown(d->second).c_str() : none);
	printf("  %s %s\n", _("changed by you:"), mine.count(key) ? _("yes") : _("no"));
	if(rule) printf("  %s %s\n", _("accepts:"), accepts(*rule).c_str());
	return 0;
}

/* tell the running compositor; false if it refused */
bool apply(const Options& o, const std::string& key, const std::string& value) {
	if(o.own_user || !for_compositor(key) || !edelib::compositor_session()) {
		if(!o.own_user)
			puts(_("Saved. A program that is running reads it the next time it starts."));
		return true;
	}
	std::string reply;
	if(edelib::compositor_command("set " + key + (value.empty() ? "" : " " + value), &reply)) {
		puts(_("Saved and applied."));
		return true;
	}
	fprintf(stderr, "ede-db: %s %s\n", _("saved, but the compositor refused it:"),
	        reply.empty() ? _("no answer") : shown(reply).c_str());
	return false;
}

int set(const Options& o, const std::string& key, const std::string& value) {
	Db db;
	if(!db.open(o.package, o.user, false)) return fail(db.error());
	const auto rule = db.key_rule(key);
	if(rule) {
		const std::string why = Db::value_error(*rule, value);
		if(!why.empty()) return fail(why + " (" + accepts(*rule) + ")");
	} else if(!o.force) {
		return fail(_("unknown key; --force sets it anyway"));
	}
	if(!db.open(o.package, o.user, true) || !db.set(key, value)) return fail(db.error());
	db.close();
	return apply(o, key, value) ? 0 : 1;
}

int unset(const Options& o, const std::string& key) {
	if(!only("", o.user).count(key)) return fail(_("you have not changed that key"));
	Db db;
	if(!db.open(o.package, o.user, true) || !db.unset(key)) return fail(db.error());
	const auto value = db.get(key);
	db.close();
	if(value) return apply(o, key, *value) ? 0 : 1;
	puts(_("Removed; it has no default. It takes effect in the next session."));
	return 0;
}

}

int main(int argc, char** argv)
{
	setlocale(LC_MESSAGES, "");
	setlocale(LC_CTYPE, "");
	bindtextdomain("edelib", EDE_LOCALEDIR);

	Options o;
	std::vector<std::string> args;
	for(int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if(a == "--user" && i + 1 < argc) {
			o.user = argv[++i];
			o.own_user = true;
		} else if(a == "--package" && i + 1 < argc) {
			o.package = argv[++i];
		} else if(a == "--force") {
			o.force = true;
		} else if(a == "-h" || a == "--help") {
			usage(stdout);
			return 0;
		} else if(a.compare(0, 2, "--") == 0) {
			usage(stderr);
			return 2;
		} else {
			args.push_back(a);
		}
	}
	const std::string command = args.empty() ? "" : args[0];
	const size_t n = args.size();

	struct stat st;
	if(stat(o.package.c_str(), &st) != 0)
		return fail(std::string(_("cannot read the package database:")) + " " + o.package);

	if(command == "set" && n == 3) return set(o, args[1], args[2]);
	if(command == "unset" && n == 2) return unset(o, args[1]);

	const bool is_list = command == "list" && n <= 2;
	if(!is_list && !((command == "get" || command == "info") && n == 2)) {
		usage(stderr);
		return 2;
	}
	Db db;
	if(!db.open(o.package, o.user, false)) return fail(db.error());
	if(is_list) return list(db, o, n == 2 ? args[1] : "");
	if(command == "info") return info(db, o, args[1]);
	const auto value = db.get(args[1]);
	if(!value) return 1;
	puts(shown(*value).c_str());
	return 0;
}
