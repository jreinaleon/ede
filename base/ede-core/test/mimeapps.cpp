#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <edelib/MimeApps.h>
#include "UnitTest.h"

static void put(const char *file, const char *text) {
	std::ofstream(file) << text;
}

UT_FUNC(MimeAppsTest, "Test the default program of a MIME type")
{
	mkdir("mimeapps", 0700);
	mkdir("mimeapps/applications", 0700);
	put("mimeapps/applications/view.desktop", "[Desktop Entry]\nExec=sh \"a b\" 50%% %f\n");
	put("mimeapps/applications/gone.desktop", "[Desktop Entry]\nExec=no-such-program %f\n");
	put("mimeapps/applications/edit.desktop", "[Desktop Entry]\nExec=sh -e\nTerminal=true\n");
	put("mimeapps/applications/ede-mimeapps.list", "[Default Applications]\nimage/png=gone.desktop;view.desktop\ntext/plain=view.desktop\n");
	put("mimeapps/applications/mimeinfo.cache", "[MIME Cache]\nimage/gif=edit.desktop;\n");
	put("mimeapps/mimeapps.list", "[Default Applications]\ntext/plain=edit.desktop\n");
	setenv("XDG_CURRENT_DESKTOP", "EDE", 1);
	setenv("XDG_CONFIG_HOME", "mimeapps/none", 1);
	setenv("XDG_CONFIG_DIRS", "mimeapps/none", 1);
	setenv("XDG_DATA_HOME", "mimeapps/none", 1);
	setenv("XDG_DATA_DIRS", "mimeapps", 1);

	/* a program that is not installed is passed over; %f and quotes */
	edelib::mimeapps::App app = edelib::mimeapps::find({"image/png"}, "/x y.png");
	UT_VERIFY(app.argv == std::vector<std::string>({"sh", "a b", "50%", "/x y.png"}));
	UT_VERIFY(!app.terminal);

	/* from the cache of the installed programs; without a field code the path goes last */
	app = edelib::mimeapps::find({"image/gif"}, "/a.gif");
	UT_VERIFY(app.argv == std::vector<std::string>({"sh", "-e", "/a.gif"}));
	UT_VERIFY(app.terminal);

	/* the parent type, and the user's choice before the desktop's */
	UT_VERIFY(!edelib::mimeapps::find({"text/x-unknown", "text/plain"}, "/a").argv.empty());
	setenv("XDG_CONFIG_HOME", "mimeapps", 1);
	UT_VERIFY(edelib::mimeapps::find({"text/plain"}, "/a").terminal);

	UT_VERIFY(edelib::mimeapps::find({"video/x-none"}, "/a").argv.empty());

	unsetenv("XDG_CONFIG_HOME");
	unsetenv("XDG_CONFIG_DIRS");
	unsetenv("XDG_DATA_HOME");
	unsetenv("XDG_DATA_DIRS");
}
