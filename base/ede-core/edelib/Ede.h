/*
 *
 * EDE specific code
 * Copyright (c) 2010-2012 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef __EDELIB_EDE_H__
#define __EDELIB_EDE_H__

#include "edelib-global.h"
#include "Nls.h"

namespace edelib {

/**
 * \class ApplicationBootstrap
 * \brief EDE application bootstrapper
 *
 * This class should not be called directly, it will be called from EDE_APPLICATION macro. It will essentially
 * setup needed assets required by application, like initialize default theme, load icons and such, and after application
 * ends, it will cleanup loaded data.
 *
 * When this class is used (via EDE_APPLICATION), it must be linked with libedelib_gui (and dependencies), as will load GUI specific code.
 */
class EDELIB_API ApplicationBootstrap {
private:
	int flags;
	void init(const char *name, const char *nls_path);
public:
	/** Initialize constructor. */
	ApplicationBootstrap(const char *name, const char *nls_path);
	/**
	 * Same, and if the first argument of the program is "--version" it prints "name version" and
	 * exits before anything else is started. EDE_APPLICATION passes the version of the program
	 * (EDE_PROGRAM_VERSION, set by ede_program()); it can be null.
	 */
	ApplicationBootstrap(const char *name, const char *nls_path, const char *version);
	/** Cleanup. */
	~ApplicationBootstrap();
};

}

/* version printed by "--version"; ede_program() defines EDE_PROGRAM_VERSION */
#ifdef EDE_PROGRAM_VERSION
# define EDE_BOOTSTRAP_VERSION_ EDE_PROGRAM_VERSION
#else
# define EDE_BOOTSTRAP_VERSION_ ((const char *)0)
#endif

/**
 * \def EDE_APPLICATION_WITH_NLS_PATH
 * \ingroup macros
 *
 * Initialize common EDE code with application name (must be binary name) and full path to locale directory.
 * With ede_program() the program also answers "--version" (see ApplicationBootstrap).
 */
#define EDE_APPLICATION_WITH_NLS_PATH(name, path)   \
	extern int FL_NORMAL_SIZE;                      \
	FL_NORMAL_SIZE = 12;                            \
	EDELIB_NS_PREPEND(ApplicationBootstrap) __ede_application_bootstrap(name, path, EDE_BOOTSTRAP_VERSION_)

/**
 * \def EDE_CONSOLE_APPLICATION_WITH_NLS_PATH
 * \ingroup macros
 *
 * Same as EDE_APPLICATION_WITH_NLS_PATH but only for console applications.
 */
#define EDE_CONSOLE_APPLICATION_WITH_NLS_PATH(name, path) \
	EDELIB_NS_PREPEND(nls_support_init(name, path)

/**
 * \def EDE_APPLICATION
 * \ingroup macros
 *
 * Initialize common EDE code with application name. This macro uses <em>PREFIX</em> value
 * to setup correct path for localization data, taken from <em>config.h</em> when
 * HAVE_CONFIG_H is defined; otherwise <em>PREFIX</em> must be defined before this header.
 */

/**
 * \def EDE_CONSOLE_APPLICATION
 * \ingroup macros
 *
 * Same as EDE_APPLICATION but is intended for console applications.
 */
/* PREFIX comes from config.h: a program that did not include it first stayed in English */
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#ifdef PREFIX
# define EDE_APPLICATION(name)         EDE_APPLICATION_WITH_NLS_PATH(name, PREFIX"/share/locale")
# define EDE_CONSOLE_APPLICATION(name) EDE_CONSOLE_APPLICATION_WITH_NLS_PATH(name, PREFIX"/share/locale")
#else
# define EDE_APPLICATION(name)         EDE_APPLICATION_WITH_NLS_PATH(name, "dummy_path")
# define EDE_CONSOLE_APPLICATION(name) EDE_CONSOLE_APPLICATION_WITH_NLS_PATH(name, "dummy_path")
#endif

#endif
