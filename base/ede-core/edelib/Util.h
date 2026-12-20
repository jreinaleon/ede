/*
 *
 * Various functions
 * Copyright (c) 2005-2007 edelib authors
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

#ifndef __EDELIB_UTIL_H__
#define __EDELIB_UTIL_H__

#include "edelib-global.h"
#include <string.h>
#include <string>
#include "edelib-global.h"
#include "Debug.h"
#include <list>

namespace edelib {

/** 
 * Get default directory where should be stored user specific
 * configuration files. Place is determined according to the
 * XDG Base Directory Specification.
 *
 * \return filled std::string with path or empty std::string if fails <b>without</b>
 * directory separator at the end
 * */
EDELIB_API std::string user_config_dir(void);

/** 
 * Get default directory where should be stored user specific
 * data files like icons. Place is determined according to the
 * XDG Base Directory Specification.
 *
 * \return filled std::string with path or empty std::string if fails <b>without</b>
 * directory separator at the end
 * */
EDELIB_API std::string user_data_dir(void);

/** 
 * Get default directory where should be stored application specific
 * cached data. Place is determined according to the
 * XDG Base Directory Specification.
 *
 * \return filled std::string with path or empty std::string if fails <b>without</b>
 * directory separator at the end
 * */
EDELIB_API std::string user_cache_dir(void);

/**
 * Get a list of directories where configuration files should be searched.
 * List is determined according to the XDG Base Directory Specification.
 *
 * \return a size of list
 * \param lst is where to put founded data
 */
EDELIB_API int system_config_dirs(std::list<std::string>& lst);

/**
 * Get a list of directories where data files should be searched.
 * List is determined according to the XDG Base Directory Specification.
 *
 * \return a size of list
 * \param lst is where to put founded data
 */
EDELIB_API int system_data_dirs(std::list<std::string>& lst);

/**
 * This function will construct a path, separating each item with a slash.
 * Each parameter will be separated with the one separator, except the case when one of the 
 * parameters contains multiple path elements separated with multiple separators.
 *
 * Also, the number of leading separators in the first parameter and the number of trailing
 * separators in the last parameter will be preserved.
 *
 * For example:
 * \code
 *   build_filename("home", "foo", "baz") == "home/foo/baz";
 *   build_filename("myplace/dir", "myfile") == "myplace/dir/myfile";
 *
 *   // keep heading separators
 *   build_filename("/home", "foo", "baz") == "/home/foo/baz";
 *   build_filename("///home", "foo", "baz") == "///home/foo/baz";
 *
 *   // keep trailing separators
 *   build_filename("/home/foo", "foofile", "baz/") == "/home/foo/foofile/baz/";
 *   build_filename("/home/foo", "foofile", "baz///") == "/home/foo/foofile/baz///";
 *
 *   // first parameter have multiple elements, it will be preserved as is
 *   build_filename("/home///foo", "//foofile///", "/baz") == "/home///foo/foofile/baz";
 *
 *   // correct trailing data, since does not match to separator
 *   build_filename("///home////foo", "//foofile///", "/baz//") == "/home/foo/foofile/baz";
 *
 *   // if given only one parameter, heading and trailing number of separator will be preserved
 *   build_filename("///home///") == "///home///";
 * \endcode
 *
 * \return constructed filename path
 * \param p1 first parameter
 * \param p2 optional second; if is NULL (default), it is ignored
 * \param p3 optional third; if is NULL (default), it is ignored
 */
EDELIB_API std::string build_filename(const char* p1, const char* p2 = NULL, const char* p3 = NULL);

/**
 * Home directory of the user: $HOME, or the passwd entry when it is not set. Empty string on failure.
 * There is no standard C++ equivalent.
 */
EDELIB_API std::string dir_home(void);

/**
 * Full path of an executable: \a fname itself when it is a regular executable file, else the first match in
 * $PATH. With \a skip_link a symbolic link found in $PATH is skipped. Empty string when nothing is found.
 * There is no standard C++ equivalent.
 */
EDELIB_API std::string file_path(const char* fname, bool skip_link = false);

}
#endif
