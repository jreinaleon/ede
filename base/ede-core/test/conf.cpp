#include <edelib/Config.h>
#include "TestIo.h"
#include <string.h>
#include "UnitTest.h"

#define CCHARP(str)           ((const char*)str)
#define STR_EQUAL(str1, str2) (strcmp(CCHARP(str1), CCHARP(str2)) == 0)

EDELIB_NS_USE

UT_FUNC(ConfigTest, "Test Config class")
{
	Config c;
	c.load("ede.conf");
	if(c) {
		UT_VERIFY(c == true);
		char buff[128];
		UT_VERIFY(c.get("Desktop", "Color", buff, sizeof(buff)-1) == true);

		UT_VERIFY( STR_EQUAL(buff, "RGB(76,108,178)") );

		int dummy;
		UT_VERIFY(c.get("Panel", "AutoHide", dummy, 33) == true);
		UT_VERIFY(dummy == 0);
		UT_VERIFY(c.get("Mouse", "Thresh", dummy, 33) == true);
		UT_VERIFY(dummy == 4);
		UT_VERIFY(c.get("IconManager", "Label Fontsize", dummy, 33) == true);
		UT_VERIFY(dummy == 10);

		float dummy2;
		UT_VERIFY(c.get("Screen", "Pattern", dummy2, 33.0) == true);
		UT_VERIFY(c.get("Mojo", "Jojo", dummy, 33) == false);

		bool dummy3;
		UT_VERIFY(c.get("Panel", "RunBrowser", dummy3, false) == true);
		UT_VERIFY( dummy3 == true );
		UT_VERIFY(c.get("Panel", "RunBrowser2", dummy3, false) == true);
		UT_VERIFY( dummy3 == true );
		UT_VERIFY(c.get("Panel", "RunBrowser3", dummy3, false) == true);
		UT_VERIFY( dummy3 == true );
		UT_VERIFY(c.get("Panel", "RunBrowser4", dummy3, false) == true);
		UT_VERIFY( dummy3 == true );
		UT_VERIFY(c.get("Panel", "RunBrowser5", dummy3, true) == true);
		UT_VERIFY( dummy3 == false );
		UT_VERIFY(c.get("Screen", "RadioPattern", dummy3, true) == true);
		UT_VERIFY( dummy3 == false );

		// section/key exist
		UT_VERIFY( c.exist("Panel") == true );
		UT_VERIFY( c.exist("IconManager") == true );
		UT_VERIFY( c.exist("Mouse") == true );
		UT_VERIFY( c.exist("Screen") == true );

		UT_VERIFY( c.key_exist("Panel", "RunBrowser") == true );
		UT_VERIFY( c.key_exist("IconManager", "Label Fontsize") == true );
		UT_VERIFY( c.key_exist("Mouse", "Thresh") == true );
		UT_VERIFY( c.key_exist("Screen", "Pattern") == true );

		UT_VERIFY( c.key_exist("Screen", "Pattern None") == false );
		UT_VERIFY( c.key_exist("ScreenXXX", "Pattern None") == false );
		UT_VERIFY( c.key_exist("Screen", "") == false );

		// test write
		c.set("Panel", "AutoHide", 45);
		c.set("Mouse", "Thresh", 65);
		c.save(".ede.conf");

		if(c.load(".ede.conf")) {
			int dd;
			UT_VERIFY(c.get("Panel", "AutoHide", dd, 0) == true);
			UT_VERIFY(dd == 45);

			UT_VERIFY(c.get("Mouse", "Thresh", dd, 0) == true);
			UT_VERIFY(dd == 65);
		}
	} else {
		UT_FAIL("No ede.conf, but expected to be");
	}
}

UT_FUNC(ConfigTestLocaleRead, "Test Config locale read")
{
	Config c;
	c.load("test.desktop");
	if(!c)
		UT_FAIL("No test.desktop, but expected to be");
	else {
		char buff[128];
		setenv("LANG", "en_US", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Home Folder") );
		unsetenv("LANG");

		// the real stuff :P
		setenv("LANG", "es_PE", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Carpeta personal") );
		unsetenv("LANG");

		setenv("LANG", "et_EE", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Kodukataloog") );
		unsetenv("LANG");

		setenv("LANG", "et_EE.iso885915", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Kodukataloog") );
		unsetenv("LANG");

		setenv("LANG", "et_EE.utf8", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Kodukataloog") );
		unsetenv("LANG");

		setenv("LANG", "eu_ES@euro", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Etxea") );
		unsetenv("LANG");

		setenv("LANG", "eu_ES.utf8", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "EtxeaUTF8") );
		unsetenv("LANG");

		setenv("LANG", "eu_ES", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Etxea") );
		unsetenv("LANG");

		setenv("LANG", "fr_BE", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Dossier personnel") );
		unsetenv("LANG");

		setenv("LANG", "fr_LU@Latin", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Dossier personnel Latin") );
		unsetenv("LANG");

		/* no translation for the language: the untranslated value (it failed before) */
		setenv("LANG", "xx_YY.UTF-8", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Home Folder") );

		/* LC_ALL and LC_MESSAGES come before LANG, as in gettext */
		setenv("LC_MESSAGES", "es_PE", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Carpeta personal") );
		setenv("LC_ALL", "et_EE", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Kodukataloog") );
		unsetenv("LC_ALL");
		unsetenv("LC_MESSAGES");
		unsetenv("LANG");

		setenv("LANG", "fr_CH.utf8", 1);
		UT_VERIFY(c.get_localized("Desktop Entry", "Name", buff, 128) == true);
		UT_VERIFY( STR_EQUAL(buff, "Dossier personnel UTF8") );
		unsetenv("LANG");

		setenv("LANG", "en_US", 1);
	}
}

UT_FUNC(ConfigTestLocaleSave, "Test Config locale save")
{
	Config c;

	setenv("LANG", "fr_CH.utf8", 1);
	c.set_localized("Sample", "Key", "value fr_CH.utf8");
	unsetenv("LANG");

	setenv("LANG", "en_US", 1);
	c.set_localized("Sample", "Key", "value en_US");
	unsetenv("LANG");

	setenv("LANG", "et_EE", 1);
	c.set_localized("Sample", "Key", "value et_EE");
	unsetenv("LANG");

	setenv("LANG", "eu_ES@euro", 1);
	c.set_localized("Sample", "Key", "value eu_ES@euro");
	unsetenv("LANG");

	c.save("foo.conf");

	c.clear();

	if(!c.load("foo.conf")) {
		UT_FAIL("No foo.conf. WTF!!! I just wrote to it !!!");
		return;
	}

	char buff[128];
	setenv("LANG", "fr_CH.utf8", 1);
	UT_VERIFY( c.get_localized("Sample", "Key", buff, 128) == true );
	UT_VERIFY( STR_EQUAL(buff, "value fr_CH.utf8") );
	unsetenv("LANG");

	setenv("LANG", "en_US", 1);
	UT_VERIFY( c.get_localized("Sample", "Key", buff, 128) == true );
	UT_VERIFY( STR_EQUAL(buff, "value en_US") );
	unsetenv("LANG");

	setenv("LANG", "et_EE", 1);
	UT_VERIFY( c.get_localized("Sample", "Key", buff, 128) == true );
	UT_VERIFY( STR_EQUAL(buff, "value et_EE") );
	unsetenv("LANG");

	setenv("LANG", "eu_ES@euro", 1);
	UT_VERIFY( c.get_localized("Sample", "Key", buff, 128) == true );
	UT_VERIFY( STR_EQUAL(buff, "value eu_ES@euro") );
	unsetenv("LANG");

	// empty one
	UT_VERIFY( c.get_localized("Sample", "Key", buff, 128) == true );
	UT_VERIFY( STR_EQUAL(buff, "value en_US") );

	std::filesystem::remove("foo.conf");
}


UT_FUNC(ConfigGetlineTest, "Test config_getline")
{
	FILE* f = fopen("test_configlongline.txt", "r");
	if(!f) {
		UT_FAIL("No test_configlongline.txt, but expected to be");
		return;
	}

	char* buff = NULL;
	int len = 0;

	// expect only 7 lines
	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key1 = value1\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key2 = value2 value2 value2 value2 value2 value2 value2\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key3 = value3 value3 value3 value3\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key4 = value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key5 = value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5  value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key6 = value 6\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key7 =\n") );

	fclose(f);
	delete [] buff;
}

UT_FUNC(ConfigGetlineTest2, "Test allocated config_getline")
{
	FILE* f = fopen("test_configlongline.txt", "r");
	if(!f) {
		UT_FAIL("No test_configlongline.txt, but expected to be");
		return;
	}

	// pre-allocate
	int len = 1024;
	char* buff = new char[len];

	// expect only 7 lines
	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key1 = value1\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key2 = value2 value2 value2 value2 value2 value2 value2\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key3 = value3 value3 value3 value3\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key4 = value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4 value4\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key5 = value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5  value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5 value5\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key6 = value 6\n") );

	UT_VERIFY( config_getline(&buff, &len, f) != -1 );
	UT_VERIFY( STR_EQUAL(buff, "key7 =\n") );

	fclose(f);
	delete [] buff;
}

UT_FUNC(ConfigTestKeepValues, "Test Config keeps values and keys exact")
{
	Config c;
	c.set("Sect", "Flag", "True");
	c.set("Sect", "Name", "short");
	c.set("Sect", "Name2", "other");

	/* reading a bool must not lowercase the stored value */
	bool b = false;
	UT_VERIFY( c.get("Sect", "Flag", b, false) == true );
	UT_VERIFY( b == true );

	char buf[16];
	UT_VERIFY( c.get("Sect", "Flag", buf, sizeof(buf)) == true );
	UT_VERIFY( STR_EQUAL(buf, "True") );

	/* keys are compared exactly, not by prefix */
	UT_VERIFY( c.get("Sect", "Name", buf, sizeof(buf)) == true );
	UT_VERIFY( STR_EQUAL(buf, "short") );
	UT_VERIFY( c.key_exist("Sect", "Nam") == false );
	UT_VERIFY( c.exist("Sec") == false );

	/* a value exactly as long as the buffer is still terminated */
	char tiny[5];
	UT_VERIFY( c.get("Sect", "Name", tiny, sizeof(tiny)) == true );
	UT_VERIFY( STR_EQUAL(tiny, "shor") );

	/* updating a key replaces its value */
	c.set("Sect", "Name", "longer value");
	UT_VERIFY( c.get("Sect", "Name", buf, sizeof(buf)) == true );
	UT_VERIFY( STR_EQUAL(buf, "longer value") );

	unsigned int sz;
	char* alloc = NULL;
	UT_VERIFY( c.get_allocated("Sect", "Name2", &alloc, sz) == true );
	UT_VERIFY( sz == 5 );
	UT_VERIFY( STR_EQUAL(alloc, "other") );
	delete [] alloc;

	UT_VERIFY( c.num_sections() == 1 );
	c.clear();
	UT_VERIFY( c.num_sections() == 0 );
	UT_VERIFY( c.exist("Sect") == false );
}
