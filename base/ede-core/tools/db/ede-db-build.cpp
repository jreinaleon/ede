/*
 * ede-db-build OUTPUT.db SCRIPT.sql...
 *
 * Makes the package database (ede.db): a new database with the schema of
 * data/schema.sql, filled by the given SQL scripts, then checked and made
 * read only. Used at build time; never run by the user.
 */
#include <edelib/Db.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <sstream>

int main(int argc, char** argv)
{
	if(argc < 3) {
		fprintf(stderr, "usage: %s OUTPUT.db SCRIPT.sql...\n", argv[0]);
		return 2;
	}
	const char* out = argv[1];
	if(unlink(out) != 0 && access(out, F_OK) == 0) {
		fprintf(stderr, "%s: cannot remove the old %s\n", argv[0], out);
		return 1;
	}

	{
		edelib::Db db;
		if(!db.open("", out, true)) {
			fprintf(stderr, "%s: %s\n", argv[0], db.error().c_str());
			return 1;
		}
		for(int i = 2; i < argc; i++) {
			std::ifstream in(argv[i], std::ios::binary);
			if(!in) {
				fprintf(stderr, "%s: cannot read %s\n", argv[0], argv[i]);
				return 1;
			}
			std::ostringstream text;
			text << in.rdbuf();
			if(!db.exec_script(text.str())) {
				fprintf(stderr, "%s: %s: %s\n", argv[0], argv[i], db.error().c_str());
				return 1;
			}
		}
	}

	// check: it opens as a package database and has something in it
	edelib::Db db;
	if(!db.open(out, "", false) || db.list().empty()) {
		fprintf(stderr, "%s: the result does not check out: %s\n", argv[0], db.error().c_str());
		return 1;
	}
	// every default has a rule and follows it
	if(!db.open(out, "", false)) {
		fprintf(stderr, "%s: %s\n", argv[0], db.error().c_str());
		return 1;
	}
	int bad = 0;
	for(const auto& [key, value] : db.list()) {
		auto rule = db.key_rule(key);
		const std::string why = rule ? edelib::Db::value_error(*rule, value) : "no row in keys.sql";
		if(!why.empty()) {
			fprintf(stderr, "%s: %s=%s: %s\n", argv[0], key.c_str(), value.c_str(), why.c_str());
			bad++;
		}
	}
	if(bad)
		return 1;
	if(chmod(out, 0444) != 0) {
		perror("chmod");
		return 1;
	}
	return 0;
}
