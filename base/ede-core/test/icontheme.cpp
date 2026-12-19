#include <stdlib.h>
#include <string>
#include <edelib/IconTheme.h>
#include <edelib/Directory.h>
#include <edelib/File.h>

#include "UnitTest.h"

EDELIB_NS_USE

static void make_file(const std::string &path, const char *content = "") {
	std::string dir = path.substr(0, path.rfind('/'));
	dir_create_with_parents(dir.c_str());
	FILE *f = fopen(path.c_str(), "w");
	if(f) { fputs(content, f); fclose(f); }
}

static std::string tail(const std::string &s, const std::string &base) {
	return s.compare(0, base.size(), base) == 0 ? s.substr(base.size()) : s;
}

/*
 * test-theme: 16x16 (Fixed), 48x48 (Threshold 2), scalable (Scalable 8-512), 32x32@2 (Scale 2,
 * ignored); it inherits test-parent, which has 22x22. hicolor has 64x64.
 */
UT_FUNC(IconThemeLookup, "Test icon theme lookup (sizes, SVG, inheritance)")
{
	char tmpl[] = "/tmp/edelib-icons-XXXXXX";
	const char *root = mkdtemp(tmpl);
	UT_VERIFY( root != NULL );
	if(!root) return;

	std::string base = std::string(root) + "/icons/";

	make_file(base + "test-theme/index.theme",
		"[Icon Theme]\nName=Test\nInherits=test-parent\n"
		"Directories=16x16/apps,48x48/apps,scalable/apps,32x32@2/apps\n"
		"[16x16/apps]\nSize=16\nType=Fixed\nContext=Applications\n"
		"[48x48/apps]\nSize=48\nType=Threshold\nContext=Applications\n"
		"[scalable/apps]\nSize=48\nMinSize=8\nMaxSize=512\nType=Scalable\nContext=Applications\n"
		"[32x32@2/apps]\nSize=32\nScale=2\nType=Fixed\nContext=Applications\n");
	make_file(base + "test-theme/16x16/apps/editor.png");
	make_file(base + "test-theme/48x48/apps/editor.png");
	make_file(base + "test-theme/scalable/apps/editor.svg");
	make_file(base + "test-theme/scalable/apps/only-svg.svg");
	make_file(base + "test-theme/16x16/apps/only-small.png");
	make_file(base + "test-theme/32x32@2/apps/hidpi.png");

	make_file(base + "test-parent/index.theme",
		"[Icon Theme]\nName=Parent\nDirectories=22x22/apps\n"
		"[22x22/apps]\nSize=22\nType=Fixed\nContext=Applications\n");
	make_file(base + "test-parent/22x22/apps/from-parent.png");
	make_file(base + "test-parent/22x22/apps/editor.png");

	make_file(base + "hicolor/index.theme",
		"[Icon Theme]\nName=Hicolor\nDirectories=64x64/apps\n"
		"[64x64/apps]\nSize=64\nType=Fixed\nContext=Applications\n");
	make_file(base + "hicolor/64x64/apps/from-hicolor.png");
	make_file(base + "hicolor/64x64/apps/only-hicolor.png");

	/* EDE's own theme is a fallback of any theme */
	make_file(base + "edeneu/index.theme",
		"[Icon Theme]\nName=Edeneu\nDirectories=32x32/apps\n"
		"[32x32/apps]\nSize=32\nType=Fixed\nContext=Applications\n");
	make_file(base + "edeneu/32x32/apps/ede-only.png");
	make_file(base + "edeneu/32x32/apps/from-hicolor.png");

	const char *old = getenv("XDG_DATA_DIRS");
	std::string saved = old ? old : "";
	setenv("XDG_DATA_DIRS", root, 1);

	IconTheme t;
	t.load("test-theme");

	/* exact Fixed size; Threshold (46..50) before Scalable in directory order */
	UT_VERIFY( tail(t.find_icon("editor", (IconSizes)16), base) == "test-theme/16x16/apps/editor.png" );
	UT_VERIFY( tail(t.find_icon("editor", (IconSizes)48), base) == "test-theme/48x48/apps/editor.png" );
	UT_VERIFY( tail(t.find_icon("editor", (IconSizes)50), base) == "test-theme/48x48/apps/editor.png" );
	/* 128 is only matched by the scalable directory: the SVG */
	UT_VERIFY( tail(t.find_icon("editor", (IconSizes)128), base) == "test-theme/scalable/apps/editor.svg" );
	/* the theme wins over its parent even when the parent has the exact size */
	UT_VERIFY( tail(t.find_icon("editor", (IconSizes)22), base) == "test-theme/scalable/apps/editor.svg" );

	UT_VERIFY( tail(t.find_icon("only-svg", (IconSizes)16), base) == "test-theme/scalable/apps/only-svg.svg" );
	/* no directory for 64: the closest size in the theme */
	UT_VERIFY( tail(t.find_icon("only-small", (IconSizes)64), base) == "test-theme/16x16/apps/only-small.png" );

	/* inherited theme, then hicolor */
	UT_VERIFY( tail(t.find_icon("from-parent", (IconSizes)22), base) == "test-parent/22x22/apps/from-parent.png" );

	/* EDE's theme after the chosen one and its parents, before hicolor */
	UT_VERIFY( tail(t.find_icon("ede-only", (IconSizes)32), base) == "edeneu/32x32/apps/ede-only.png" );
	UT_VERIFY( tail(t.find_icon("from-hicolor", (IconSizes)64), base) == "edeneu/32x32/apps/from-hicolor.png" );

	UT_VERIFY( tail(t.find_icon("only-hicolor", (IconSizes)16), base) == "hicolor/64x64/apps/only-hicolor.png" );

	/* Scale=2 directories are skipped */
	UT_VERIFY( t.find_icon("hidpi", (IconSizes)32).empty() );
	UT_VERIFY( t.find_icon("missing", (IconSizes)32).empty() );

	/* with an extension */
	UT_VERIFY( tail(t.find_icon("editor.svg", (IconSizes)48), base) == "test-theme/scalable/apps/editor.svg" );

	if(old) setenv("XDG_DATA_DIRS", saved.c_str(), 1);
	else unsetenv("XDG_DATA_DIRS");

	std::string cmd = std::string("rm -rf ") + root;
	if(system(cmd.c_str()) != 0) { /* nothing to do: it is only cleanup */ }
}
