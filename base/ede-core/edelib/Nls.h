/*
 *
 * Locale functions
 * Copyright (c) 2005-2010 edelib authors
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

#ifndef __EDELIB_NLS_H__
#define __EDELIB_NLS_H__

#include "edelib-global.h"

#ifdef USE_NLS
# include <libintl.h>
/* 
 * this definition is used when edelib library code is compiled, so we
 * can get edelib specific translations from edelib mo file
 */
# ifdef USE_EDELIB_GETTEXT_DOMAIN
#  define _(s) dgettext("edelib", s)
/* a module loaded by another program (a panel applet) has a domain of its own */
# elif defined(EDE_TEXT_DOMAIN)
#  define _(s) dgettext(EDE_TEXT_DOMAIN, s)
# else
#  define _(s) gettext(s)
# endif
#else
# include <libintl.h>
# ifndef textdomain
#  define textdomain(domain) ((const char*)domain)
# endif
# ifndef bindtextdomain
#  define bindtextdomain(domain, dir) ((const char*)dir)
# endif
# ifndef bind_textdomain_codeset
#  define bind_textdomain_codeset(domain, codeset) ((const char*)codeset)
# endif
# ifndef _
#  define _(s)  (s)
# endif
#endif

#define N_(s) (s)

/*
 * Translates, in the caller's text domain, the labels of a static menu (Fl_Menu_Item[]) whose
 * texts are marked with N_(): a static initializer runs before the locale is set. Call it
 * before the menu is first shown; entries that already hold an image label are left alone.
 */
template <class Item, unsigned long N> static inline void ede_translate_menu(Item (&menu)[N]) {
	for(Item &item : menu)
		if(item.text && item.labeltype_ == 0)
			item.text = _(item.text);
}

namespace edelib {

/**
 * Forces current locale to be set to "C".
 *
 * The main intent for this function is to provide uniform data representation for some 
 * functions across locales. For example, <i>strtod</i> or <i>printf</i> family depends on current locale and 
 * if you want predictable behaviour or reading/writing across locales, the best way is to set "C" locale, call 
 * this functions and restore previous locale.
 *
 * nls_locale_to_c() will return information of current locale, which is allocated c-string. You should not
 * free it, use nls_locale_from_c(ret_value) instead, like:
 * \code
 *   char* loc = nls_locale_to_c();
 *   strtod(...)
 *   nls_locale_from_c(loc);
 * \endcode
 *
 * \return old locale. It can return NULL if NLS is disabled; nls_locale_from_c() will handle that too.
 */
EDELIB_API char* nls_locale_to_c(void);

/**
 * Restore locale set with nls_locale_to_c().
 * \param old is previous locale retrieved with nls_locale_to_c()
 */
EDELIB_API void nls_locale_from_c(char* old);

/**
 * A shorthand for textdomain() and bindtextdomain()
 *
 * This function can be called before application starts, like:
 * \code
 *   int main()
 *   {
 *      // LOCALEDIR should be set somewhere
 *      // and advice is to use autoconf for that
 *      nls_support_init("my_killer_app", LOCALEDIR);
 *
 *      // app init, starting and etc.
 *   }
 * \endcode
 *
 * \todo  what should set_textdomain_dir() and set_textdomain() return when NLS is disabled?
 *
 * \param appname is a set of translatable messages, coresponding to the target application's executable
 * \param dir the base directory for appname
 */
EDELIB_API void nls_support_init(const char* appname, const char* dir);

}
#endif
