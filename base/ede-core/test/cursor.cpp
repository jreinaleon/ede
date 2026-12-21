#include <edelib/CompositorSession.h>
#include "TestIo.h"
#include <stdlib.h>
#include <sys/stat.h>
#include <fstream>
#include <string>
#include "UnitTest.h"

EDELIB_NS_USE

static void put32(std::ofstream &f, unsigned v) {
	for(int i = 0; i < 4; i++) f.put((char)((v >> (8 * i)) & 0xff));
}

UT_FUNC(CursorThemeSizesTest, "Test cursor theme sizes")
{
	const char *old = getenv("XDG_DATA_HOME");
	std::string saved = old ? old : "";

	char tmpl[] = "/tmp/edelib-cursor-XXXXXX";
	char *dir = mkdtemp(tmpl);
	UT_VERIFY(dir != NULL);
	setenv("XDG_DATA_HOME", dir, 1);

	std::string icons = std::string(dir) + "/icons";
	for(const std::string &d : { icons, icons + "/edetest-a", icons + "/edetest-a/cursors",
	                             icons + "/edetest-b", icons + "/edetest-c", icons + "/edetest-c/cursors" })
		mkdir(d.c_str(), 0700);

	{
		std::ofstream f(icons + "/edetest-a/cursors/left_ptr", std::ios::binary);
		f.write("Xcur", 4);
		put32(f, 16); put32(f, 0x10000); put32(f, 3);
		put32(f, 0xfffd0002); put32(f, 32); put32(f, 0);
		put32(f, 0xfffd0001); put32(f, 99); put32(f, 0); /* a comment, not an image */
		put32(f, 0xfffd0002); put32(f, 64); put32(f, 0);
	}
	std::ofstream(icons + "/edetest-b/index.theme") << "[Icon Theme]\nInherits=edetest-a\n";
	std::ofstream(icons + "/edetest-c/cursors/left_ptr") << "not a cursor";

	std::set<int> expected = { 32, 64 };
	UT_VERIFY( cursor_theme_sizes("edetest-a") == expected );
	UT_VERIFY( cursor_theme_sizes("edetest-b") == expected );
	UT_VERIFY( cursor_theme_sizes("edetest-c").empty() );
	UT_VERIFY( cursor_theme_sizes("edetest-none").empty() );

	const char *h = getenv("HOME");
	std::string home = h ? h : "";
	setenv("HOME", dir, 1);
	mkdir((icons + "/default").c_str(), 0700);
	std::ofstream(icons + "/default/index.theme") << "[Icon Theme]\nInherits=edetest-b\n";
	UT_VERIFY( cursor_theme_default() == "edetest-a" );
	setenv("HOME", home.c_str(), 1);

	if(saved.empty()) unsetenv("XDG_DATA_HOME");
	else setenv("XDG_DATA_HOME", saved.c_str(), 1);
}
