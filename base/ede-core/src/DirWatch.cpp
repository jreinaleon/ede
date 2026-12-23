/*
 *
 * Directory changes notifier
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

#ifdef HAVE_CONFIG_H
#include <edelib/Nls.h>
#include <config.h>
#endif

#include <edelib/DirWatch.h>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <edelib/Debug.h>
#include <edelib/Util.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <edelib/Handle.h>
#include <list>

/*
 * NOTE: DirWatch.cpp revision 2081 contained dnotify implementation
 * but was removed due bad performances (that is why gamin was invented).
 * This note is for me in case I need to dig out dnotify support again :-P
 */
namespace edelib {

DirWatch* DirWatch::pinstance = NULL;

bool DirWatch::init(void) {
	if(DirWatch::pinstance == NULL)
		DirWatch::pinstance = new DirWatch;

	return DirWatch::pinstance->init_backend();
}

void DirWatch::shutdown(void) {
	/* not a static owner: nothing of FLTK may be touched from an exit handler */
	delete DirWatch::pinstance;
	DirWatch::pinstance = NULL;
}

DirWatch* DirWatch::instance() {
	EASSERT(DirWatch::pinstance != NULL && _("Did you run DirWatch::init() ?"));
	return DirWatch::pinstance;
}

bool DirWatch::add(const char* dir, int flags) {
	return DirWatch::instance()->add_entry(dir, flags);
}

bool DirWatch::remove(const char* dir) {
	return DirWatch::instance()->remove_entry(dir);
}

void DirWatch::callback(DirWatchCallback& cb, void* data) {
	DirWatch::instance()->add_callback(cb, data);
}

DirWatchNotifier DirWatch::notifier(void) {
	return DirWatch::instance()->get_notifier();
}

}

#ifdef HAVE_INOTIFY
	#include "DirWatchInotify.cpp"
#else
	#include "DirWatchGeneric.cpp"
#endif
