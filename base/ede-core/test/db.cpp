#include <edelib/Db.h>
#include "TestIo.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "UnitTest.h"

EDELIB_NS_USE

// Tests run in the build test directory; the files are private to this test.
static const char* PKG  = "db-test-pkg.db";
static const char* USER = "db-test-dir/sub/user.db";

static void clean(void)
{
	unlink(PKG);
	unlink(USER);
	rmdir("db-test-dir/sub");
	rmdir("db-test-dir");
}

UT_FUNC(DbTest, "Test Db")
{
	clean();

	// the package database, as the build makes it
	{
		Db pkg;
		UT_VERIFY(pkg.open("", PKG, true));
		UT_VERIFY(pkg.exec_script("INSERT INTO settings VALUES ('a.one','1'),('a.two','x'),('b.one','2');"
		                          "INSERT INTO bindings VALUES ('Ctrl+Alt+F1','switch-vt','1'),('Alt+Button1','move-window','');"));
	}

	// no user database: reads the package, cannot write
	Db db;
	UT_VERIFY(db.open(PKG, USER, false));
	UT_VERIFY(db.get("a.one").value_or("") == "1");
	UT_VERIFY(!db.get("missing").has_value());
	UT_VERIFY(db.get("missing", "dflt") == "dflt");
	UT_VERIFY(db.get_long("a.one", 9) == 1);
	UT_VERIFY(db.get_long("a.two", 9) == 9);
	UT_VERIFY(db.list("a.").size() == 2);
	UT_VERIFY(db.bindings().size() == 2);
	UT_VERIFY(!db.set("a.one", "5"));
	UT_VERIFY(!std::filesystem::is_regular_file(USER));

	// the user's database is created, with its directories, at the first writable open
	UT_VERIFY(db.open(PKG, USER, true));
	UT_VERIFY(std::filesystem::is_regular_file(USER));
	UT_VERIFY(db.set("a.one", "5"));
	UT_VERIFY(db.set("c.new", "it's \"quoted\"; DROP TABLE settings;--"));
	UT_VERIFY(db.get_long("a.one", 9) == 5);
	UT_VERIFY(db.get("c.new").value_or("") == "it's \"quoted\"; DROP TABLE settings;--");
	UT_VERIFY(db.list().size() == 4);

	// the user's value wins; removing it shows the package's again
	UT_VERIFY(db.unset("a.one"));
	UT_VERIFY(db.get_long("a.one", 9) == 1);

	// bindings: override, hide a package one, add one, give the package one back
	UT_VERIFY(db.bind("Ctrl+Alt+F1", "exec", "foot"));
	UT_VERIFY(db.unbind("Alt+Button1"));
	UT_VERIFY(db.bind("Super+T", "exec", "foot"));
	std::vector<Db::Binding> b = db.bindings();
	UT_VERIFY_EQUAL(b.size(), 2u);
	UT_VERIFY(b.size() == 2 && b[0].combo == "Ctrl+Alt+F1" && b[0].action == "exec" && b[0].arg == "foot");
	UT_VERIFY(!db.bind("x", "", ""));
	UT_VERIFY(!db.bind(std::string(200, 'k'), "exec", ""));    // CHECK constraint
	UT_VERIFY(db.unbind("Super+T"));
	UT_VERIFY_EQUAL(db.bindings().size(), 1u);

	// what the user wrote survives a reopen (read only now)
	UT_VERIFY(db.open(PKG, USER, false));
	UT_VERIFY(db.get("c.new").has_value());
	UT_VERIFY(db.bindings().size() == 1);

	// wrong schema version and non-databases are refused, with a message
	UT_VERIFY(db.open(PKG, USER, true));
	UT_VERIFY(db.exec_script("PRAGMA user_version = 7;"));
	UT_VERIFY(!db.open(PKG, USER, false));
	UT_VERIFY(!db.is_open());
	UT_VERIFY(!db.error().empty());
	FILE* f = fopen(USER, "w");
	UT_VERIFY(f != 0);
	if(f) { fputs("this is not a database, just text, long enough to not look like an empty file....", f); fclose(f); }
	UT_VERIFY(!db.open(PKG, USER, false));
	UT_VERIFY(!db.open("db-test-nope.db", "", false));

	// a closed object answers with nothing instead of crashing
	UT_VERIFY(!db.get("a.one").has_value());
	UT_VERIFY(db.bindings().empty());
	UT_VERIFY(!db.set("a", "b"));

	db.close();
	clean();
}

UT_FUNC(DbKeyTest, "Test Db key rules")
{
	clean();
	{
		Db pkg;
		UT_VERIFY(pkg.open("", PKG, true));
		UT_VERIFY(pkg.exec_script("CREATE TABLE keys(name TEXT PRIMARY KEY, type TEXT, min REAL, max REAL,"
		                          " choices TEXT NOT NULL DEFAULT '', description TEXT NOT NULL);"
		                          "INSERT INTO keys VALUES ('a.n','int',1,10,'','number'),"
		                          "('out.*.scale','real',1,4,'','scale'),('out.x.scale','int',1,2,'','exact');"));
	}
	Db db;
	UT_VERIFY(db.open(PKG, "", false));
	UT_VERIFY_EQUAL(db.key_rules().size(), 3u);
	UT_VERIFY(!db.key_rule("missing").has_value());
	UT_VERIFY(db.key_rule("out.x.scale")->type == "int");   // the exact name wins
	UT_VERIFY(db.key_rule("out.eDP-1.scale")->type == "real");

	auto ok = [](const char* type, const char* value, const char* choices = "") {
		return Db::value_error(Db::KeyRule{"k", type, 1.0, 10.0, choices, ""}, value).empty();
	};
	UT_VERIFY(ok("int", "1") && ok("int", "10"));
	UT_VERIFY(!ok("int", "0") && !ok("int", "11") && !ok("int", "1.5") && !ok("int", "2x") && !ok("int", ""));
	UT_VERIFY(ok("real", "1.5") && !ok("real", "1e1") && !ok("real", "nan") && !ok("real", "1."));
	UT_VERIFY(ok("bool", "0") && ok("bool", "1") && !ok("bool", "yes"));
	UT_VERIFY(ok("enum", "b", "a|b") && !ok("enum", "c", "a|b") && !ok("enum", "", "a|b"));
	UT_VERIFY(ok("color", "#A0b1c2") && !ok("color", "#12345") && !ok("color", "red"));
	UT_VERIFY(ok("mode", "preferred") && ok("mode", "1920x1080@60") && ok("mode", "800x600") && !ok("mode", "800@x6"));
	UT_VERIFY(ok("position", "auto") && ok("position", "-1280,0") && !ok("position", "1280"));
	UT_VERIFY(ok("text", "abc") && !ok("text", "abcdefghijk") && !ok("text", "a\nb"));
	UT_VERIFY(ok("name", "Adwaita") && !ok("name", "a/b") && !ok("name", ".."));
	clean();
}
