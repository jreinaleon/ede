#include <edelib/Util.h>
#include "TestIo.h"
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>  // getenv
#include "UnitTest.h"

EDELIB_NS_USE

#define STR_EQUAL(str1, str2) (str1 == str2)

#define STORE_ENV(name, to, ptr) \
do {                             \
	ptr = getenv(name);          \
	if(ptr)                      \
		to = ptr;                \
} while(0)

/*
 * Ironically, we will use setenv() for actual setting.
 * Hoping before this call, everything was passed fine ;-).
 *
 * Hey, these are test; I'm not expecting they save the world if
 * they crashes :-P
 */
#define RESTORE_ENV(name, from)               \
do {                                          \
	if(!from.empty())                         \
		setenv(name, from.c_str(), 1); \
} while(0)

UT_FUNC(XDGPathTest, "Test XDG paths")
{
	// save previous values
	char* p;
	std::string config_home, data_home, cache_home, data_dirs, config_dirs;

	STORE_ENV("XDG_CONFIG_HOME", config_home, p);
	STORE_ENV("XDG_DATA_HOME", data_home, p);
	STORE_ENV("XDG_CACHE_HOME", cache_home, p);
	STORE_ENV("XDG_DATA_DIRS", data_dirs, p);
	STORE_ENV("XDG_CONFIG_DIRS", config_dirs, p);

	setenv("XDG_CONFIG_HOME", "/dummy/place", 1);
	UT_VERIFY( STR_EQUAL(user_config_dir(), "/dummy/place") );
	unsetenv("XDG_CONFIG_HOME");

	setenv("XDG_DATA_HOME", "/", 1);
	UT_VERIFY( STR_EQUAL(user_data_dir(), "/") );

	setenv("XDG_DATA_HOME", "/baz", 1);
	UT_VERIFY( STR_EQUAL(user_data_dir(), "/baz") );
	unsetenv("XDG_DATA_HOME");

	setenv("XDG_CACHE_HOME", "/", 1);
	UT_VERIFY( STR_EQUAL(user_cache_dir(), "/") );

	setenv("XDG_CACHE_HOME", "/home/foo", 1);
	UT_VERIFY( STR_EQUAL(user_cache_dir(), "/home/foo") );
	unsetenv("XDG_CACHE_HOME");

	setenv("XDG_CACHE_HOME", "/home/foo/withslash/", 1);
	UT_VERIFY( STR_EQUAL(user_cache_dir(), "/home/foo/withslash") );
	unsetenv("XDG_CACHE_HOME");

	std::list<std::string> lst;
	setenv("XDG_DATA_DIRS", "/home/foo:/home/baz:/home/taz", 1);
	int ret = system_data_dirs(lst);

	std::list<std::string>::iterator it = lst.begin();

	UT_VERIFY( ret == 3 );
	UT_VERIFY( (*it) == "/home/foo" );
	++it;
	UT_VERIFY( (*it) == "/home/baz" );
	++it;
	UT_VERIFY( (*it) == "/home/taz" );

	unsetenv("XDG_DATA_DIRS");
	lst.clear();

	setenv("XDG_DATA_DIRS", "/home/foo", 1);
	ret = system_data_dirs(lst);
	it = lst.begin();

	UT_VERIFY( ret == 1 );
	UT_VERIFY( (*it) == "/home/foo" );

	unsetenv("XDG_DATA_DIRS");
	lst.clear();

	// in case of empty XDG_DATA_DIRS
	ret = system_data_dirs(lst);
	it = lst.begin();

	UT_VERIFY( ret == 2 );

	if(ret == 2) {
		UT_VERIFY( (*it) == "/usr/local/share" );
		++it;
		UT_VERIFY( (*it) == "/usr/share" );
	}

	lst.clear();

	setenv("XDG_CONFIG_DIRS", "/etc/myconf:/etc/yourconf:/usr/local/share/conf:/some/path/conf", 1);
	ret = system_config_dirs(lst);
	it = lst.begin();

	UT_VERIFY( ret == 4 );

	if(ret == 4) {
		UT_VERIFY( (*it) == "/etc/myconf" );
		++it;
		UT_VERIFY( (*it) == "/etc/yourconf" );
		++it;
		UT_VERIFY( (*it) == "/usr/local/share/conf" );
		++it;
		UT_VERIFY( (*it) == "/some/path/conf" );
	}

	unsetenv("XDG_CONFIG_DIRS");
	lst.clear();

	setenv("XDG_CONFIG_DIRS", "/etc/mydirconf", 1);
	ret = system_config_dirs(lst);
	it = lst.begin();

	UT_VERIFY( ret == 1 );
	UT_VERIFY( lst.size() == 1 );
	UT_VERIFY( (*it) == "/etc/mydirconf" );

	unsetenv("XDG_CONFIG_DIRS");
	lst.clear();

	// in case of empty XDG_CONFIG_DIRS
	ret = system_config_dirs(lst);
	it = lst.begin();

	UT_VERIFY( ret == 1 );
	UT_VERIFY( (*it) == "/etc/xdg" );

	RESTORE_ENV("XDG_CONFIG_HOME", config_home);
	RESTORE_ENV("XDG_DATA_HOME", data_home);
	RESTORE_ENV("XDG_CACHE_HOME", cache_home);
	RESTORE_ENV("XDG_DATA_DIRS", data_dirs);
	RESTORE_ENV("XDG_CONFIG_DIRS", config_dirs);
}

UT_FUNC(PathBuildTest, "Test build_filename")
{
	std::string s = build_filename("foo", "baz", "taz");
	UT_VERIFY( s == "foo/baz/taz" );

	s = build_filename("/foo", "baz", "taz/");
	UT_VERIFY( s == "/foo/baz/taz/" );

	s = build_filename("///foo///", "///baz///", "///taz///");
	UT_VERIFY( s == "///foo/baz/taz///" );

	s = build_filename("/foo/baz////", "baz", "myfile.txt/");
	UT_VERIFY( s == "/foo/baz/baz/myfile.txt/" );

	s = build_filename("home", "myfile.txt");
	UT_VERIFY( s == "home/myfile.txt" );

	s = build_filename("////home////");
	UT_VERIFY( s == "////home////" );

	s = build_filename("/home////", "demo");
	UT_VERIFY( s == "/home/demo" );

	s = build_filename("foo", NULL, "baz");
	UT_VERIFY( s == "foo/baz" );

	s = build_filename("//////foo/////baz/////", "taz", "///gaz//////");
	UT_VERIFY( s == "//////foo/////baz/taz/gaz//////" );
}

UT_FUNC(DirHomeTest, "Test dir_home()")
{
	const char *old = getenv("HOME");
	std::string keep = old ? old : "";
	setenv("HOME", "/some/home", 1);
	UT_VERIFY( dir_home() == "/some/home" );

	/* without $HOME it comes from the passwd entry, which is an absolute path */
	unsetenv("HOME");
	std::string h = dir_home();
	UT_VERIFY( h.empty() || h[0] == '/' );

	if(old) setenv("HOME", keep.c_str(), 1);
}

UT_FUNC(FilePathTest, "Test file_path()")
{
	UT_VERIFY( file_path("env") == "/usr/bin/env" || file_path("env") == "/bin/env" );
	UT_VERIFY( file_path("/bin/sh") == "/bin/sh" );
	UT_VERIFY( file_path("this-should-not-exists") == "" );
	UT_VERIFY( file_path("") == "" );
	UT_VERIFY( file_path("x/y/z") == "" );

	/* a directory is not a program, and a missing PATH finds nothing */
	UT_VERIFY( file_path("/usr/bin") == "" );
	char *saved = getenv("PATH");
	std::string keep = saved ? saved : "";
	unsetenv("PATH");
	UT_VERIFY( file_path("env") == "" );
	setenv("PATH", keep.c_str(), 1);
}
