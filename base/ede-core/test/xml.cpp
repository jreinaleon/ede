#include <stdio.h>
#include <string.h>
#include <string>
#include <edelib/Xml.h>

#include "UnitTest.h"

EDELIB_NS_USE

UT_FUNC(XmlTest, "Test XML")
{
	pugi::xml_document doc;
	UT_VERIFY( xml_load_file(doc, "test.xml") );

	pugi::xml_node start = doc.child("start");
	UT_VERIFY( strcmp(start.child("node1").attribute("param").value(), "value1") == 0 );
	UT_VERIFY( strcmp(start.child("node2").attribute("param").value(), "value2") == 0 );

	UT_VERIFY( !xml_load_file(doc, "this-file-does-not-exist.xml") );
}

UT_FUNC(XmlOldDeclaration, "Test XML with the old EDE declaration")
{
	/* "<? xml" was written by old EDE tools; it has to keep loading */
	FILE *f = fopen("old-decl.xml", "w");
	UT_VERIFY( f != NULL );
	if(!f) return;
	fputs("<? xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<ede-settings>\n"
	      " <setting name=\"Fltk/Background\" type=\"color\" red=\"1\" green=\"2\" blue=\"3\" />\n"
	      "</ede-settings>\n", f);
	fclose(f);

	pugi::xml_document doc;
	UT_VERIFY( xml_load_file(doc, "old-decl.xml") );
	UT_VERIFY( doc.child("ede-settings").child("setting").attribute("blue").as_int() == 3 );

	/* and saving writes a valid declaration */
	UT_VERIFY( xml_save_file(doc, "old-decl.xml") );
	pugi::xml_document again;
	UT_VERIFY( again.load_file("old-decl.xml") );
	UT_VERIFY( again.child("ede-settings").child("setting").attribute("red").as_int() == 1 );
	remove("old-decl.xml");
}
