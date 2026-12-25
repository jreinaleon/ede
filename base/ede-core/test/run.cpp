#include <sys/param.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <edelib/Run.h>

#include "UnitTest.h"

EDELIB_NS_USE

UT_FUNC(RunSyncTest, "Test run_sync()")
{
	UT_VERIFY( run_sync("/this/file/should/not/exists") == RUN_NOT_FOUND );
	UT_VERIFY( run_sync("/this/file/should/not/exists") == RUN_NOT_FOUND );
	UT_VERIFY( run_sync("this-file-is-local-and-does-not-exists") == RUN_NOT_FOUND );

	UT_VERIFY( run_sync("pwd") == 0 );

	UT_VERIFY( run_sync("./ede.conf") == RUN_NO_ACCESS );
}

UT_FUNC(RunSyncStupidTar, "Test run_sync() + stupid tar")
{
#if defined(BSD)
	/* BSD's get it correctly */
	UT_VERIFY( run_sync("/usr/bin/tar") == 1 );
	UT_VERIFY( run_sync("tar") == 1 );
#elif defined(sun) || defined(__sun)
	/* solaris get it correctly, except 'tar' without path, where GNU version will be preferred if installed */
	UT_VERIFY( run_sync("/usr/bin/tar") == 1 );
#else
	/* tar returns '2' on linux if executed without parameters, which is interpreted as RUN_NOT_FOUND; stupid!!! */
	UT_VERIFY( run_sync("/bin/tar") == RUN_NOT_FOUND );
	UT_VERIFY( run_sync("tar") == RUN_NOT_FOUND );
#endif
}

UT_FUNC(RunAsync, "Test run_async()")
{
	UT_VERIFY( run_async("/this/file/should/not/exists") == RUN_NOT_FOUND );
	UT_VERIFY( run_async("/this/file/should/not/exists") == RUN_NOT_FOUND );
	UT_VERIFY( run_async("this-file-is-local-and-does-not-exists") == RUN_NOT_FOUND );

	/* it always returns 0 when is run in async mode  */
	UT_VERIFY( run_async("pwd") == 0 );

	/* always '0' */
	UT_VERIFY( run_async("tar") == 0 );

	UT_VERIFY( run_async("./ede.conf") == RUN_NO_ACCESS );
}

UT_FUNC(RunSyncKilled, "Test run_sync() with a killed program")
{
	/* a program ended by a signal is not a success */
	UT_VERIFY( run_sync("/bin/sh -c 'kill -TERM $$'") == 15 );
}

UT_FUNC(RunTestArgs, "Test run_sync with many arguments")
{
	/* 10 and 20 words: the argument array has to grow and still keep room for the final NULL */
	UT_VERIFY( run_sync("/bin/true 1 2 3 4 5 6 7 8 9") == 0 );
	UT_VERIFY( run_sync("/bin/true 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19") == 0 );
	UT_VERIFY( run_sync("/bin/false 1 2 3 4 5 6 7 8 9") != 0 );
}

UT_FUNC(RunTestLongAndQuoted, "Test run_sync with long and quoted arguments")
{
	/* commands longer than the old 128 byte buffer were cut */
	std::string word(300, 'x');
	std::string cmd = "/bin/sh -c 'test ${#1} -eq 300' sh " + word;
	UT_VERIFY( run_sync("%s", cmd.c_str()) == 0 );

	/* quotes keep blanks inside one argument */
	UT_VERIFY( run_sync("/bin/sh -c 'test \"$1\" = \"a b\"' sh 'a b'") == 0 );
	UT_VERIFY( run_sync("/bin/sh -c 'test \"$1\" = \"a b\"' sh \"a b\"") == 0 );
	UT_VERIFY( run_sync("/bin/sh -c 'test \"$1\" = \"a b\"' sh a\\ b") == 0 );
	UT_VERIFY( run_sync("/bin/sh -c 'test \"$1\" = \"a\\\"b\"' sh \"a\\\"b\"") == 0 );
	UT_VERIFY( run_sync("/bin/sh -c 'test $# -eq 2' sh a b") == 0 );
}

UT_FUNC(RunTestShellQuote, "Test shell_quote() as one word for run_sync")
{
	UT_VERIFY( shell_quote("a b") == "'a b'" );
	UT_VERIFY( shell_quote("it's") == "'it'\\''s'" );
	UT_VERIFY( shell_quote(NULL) == "''" );

	/* what run_sync gets back is the original text, as one argument */
	UT_VERIFY( run_sync("/bin/sh -c 'test \"$1\" = \"new folder\"' sh %s", shell_quote("new folder").c_str()) == 0 );
	/* 8 characters with a quote, double quotes and a space */
	UT_VERIFY( run_sync("/bin/sh -c 'test ${#1} -eq 8' sh %s", shell_quote("it's \"x\"").c_str()) == 0 );
	UT_VERIFY( run_sync("/bin/sh -c 'test $# -eq 1' sh %s", shell_quote("a b c").c_str()) == 0 );
}
