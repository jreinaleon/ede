#include <stdio.h>
#include <strings.h>
#include <edelib/MimeType.h>
#include "TestIo.h"

#include "UnitTest.h"

EDELIB_NS_USE

UT_FUNC(MimeTypeTest, "Test MimeType")
{
	MimeType mt;
	UT_VERIFY( mt.set("mime.cpp") == true );
	UT_VERIFY( mt.type() == "text/x-c++src" );
	UT_VERIFY( mt.comment() == "C++ source code" );
	UT_VERIFY( mt.icon_name() == "text-x-c++src" );

	/* unrecognized */
	mt.set("ede.conf");
	UT_VERIFY( mt.type() == "application/octet-stream" );
	/* the current MIME database capitalizes the comments ("Unknown"): compare ignoring case */
	UT_VERIFY( strcasecmp(mt.comment().c_str(), "unknown") == 0 );
	UT_VERIFY( mt.icon_name() == "application-octet-stream");

	/* the type is deduced from the name but the file must exist: create an empty one
	 * (it used to depend on Jam leaving a real mime.o here) */
	FILE* fo = fopen("mime_test_object.o", "w");
	if(fo)
		fclose(fo);
	mt.set("mime_test_object.o");
	UT_VERIFY( mt.type() == "application/x-object" );

	/* duplicate, should not reload comment */
	UT_VERIFY( strcasecmp(mt.comment().c_str(), "object code") == 0 );
	UT_VERIFY( strcasecmp(mt.comment().c_str(), "object code") == 0 );
	UT_VERIFY( strcasecmp(mt.comment().c_str(), "object code") == 0 );
	remove("mime_test_object.o");

	mt.set("perf/asciidoc.html");
	/* perf/asciidoc.html is XHTML: depending on the MIME database it can be text/html or application/xhtml+xml */
	UT_VERIFY( mt.type() == "text/html" || mt.type() == "application/xhtml+xml" );
	UT_VERIFY( mt.icon_name() == "text-html" );

	/* duplicate, should not run tokenizer */
	UT_VERIFY( mt.icon_name() == "text-html" );
	UT_VERIFY( mt.icon_name() == "text-html" );
	UT_VERIFY( mt.icon_name() == "text-html" );

	/* empty mime, do nothing */
	MimeType mt2;
	UT_VERIFY( mt2.type() == "" );
	UT_VERIFY( mt2.comment() == "" );
	UT_VERIFY( mt2.icon_name() == "" );

	mt.set("/usr");

	UT_VERIFY( mt.type() == "inode/directory" );
	UT_VERIFY( mt.icon_name() == "folder" );
}

UT_FUNC(MimeTypeTestCaveat, "Test MimeType caveats")
{
	MimeType mt;

	std::filesystem::create_directory(".e");
	mt.set(".e");

	UT_VERIFY( mt.type() == "inode/directory" );
	UT_VERIFY( mt.icon_name() == "folder") ;

	std::filesystem::remove(".e");

	std::filesystem::create_directory(".emacs.d");
	mt.set(".emacs.d");

	UT_VERIFY( mt.type() == "inode/directory" );
	UT_VERIFY( mt.icon_name() == "folder") ;

	std::filesystem::remove(".emacs.d");

	/* this would crash previous xdgmime changes on NetBSD (Bug 155) */
	mt.set("/");
	UT_VERIFY( mt.type() == "inode/directory" );
}
