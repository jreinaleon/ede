#include <edelib/Db.h>
#include <edelib/FileTest.h>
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
	UT_VERIFY(!file_test(USER, FILE_TEST_IS_REGULAR));

	// the user's database is created, with its directories, at the first writable open
	UT_VERIFY(db.open(PKG, USER, true));
	UT_VERIFY(file_test(USER, FILE_TEST_IS_REGULAR));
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
