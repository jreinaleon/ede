/*
 *
 * Resource reader and writer
 * Copyright (c) 2008-2009 edelib authors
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

#include <edelib/Nls.h>
#include <unistd.h>
#include <edelib/Resource.h>
#include <edelib/Config.h>
#include <edelib/Debug.h>
#include <edelib/Util.h>
#include <filesystem>

#define CONFIG_FILE_SUFFIX ".conf"

namespace edelib {

typedef std::list<std::string> StrList;
typedef std::list<std::string>::iterator StrListIter;

static bool locate_resource_sys(const char* name, std::string& path, bool is_config) {
	StrList dirs;

	if(is_config)
		system_config_dirs(dirs);
	else
		system_data_dirs(dirs);

	StrListIter it = dirs.begin(), it_end = dirs.end();
	
	for(; it != it_end; ++it) {
		*it += '/';
		*it += name;

		if(access((*it).c_str(), F_OK) == 0) {
			path = *it;
			return true;
		}
	}

	path.clear();
	return false; 
}

static bool locate_resource_user(const char* name, std::string& path, bool is_config) {
	if(is_config)
		path = user_config_dir();
	else
		path = user_data_dir();

	path += '/';
	path += name;

	if(access(path.c_str(), F_OK) == 0)
		return true;

	path.clear();
	return false;
}

static std::string locate_resource(const char* name, ResourceType r, bool is_config) {
	std::string ret;

	switch(r) {
		case RES_USER_ONLY:
			/* can be empty; intentional */
			locate_resource_user(name, ret, is_config);
			break;
		case RES_SYS_ONLY:
			/* can be empty; intentional */
			locate_resource_sys(name, ret, is_config);
			break;
		case RES_USER_FIRST:
			if(!locate_resource_user(name, ret, is_config))
				locate_resource_sys(name, ret, is_config);
			break;
		case RES_SYS_FIRST:
			if(!locate_resource_sys(name, ret, is_config))
				locate_resource_user(name, ret, is_config);
			break;
		default:
			E_ASSERT(0 && _("Unknown resource type"));
	}

	return ret;
}

Resource::Resource() {
}

Resource::~Resource() {
	clear();
}

bool Resource::load(const char* domain, const char* prefix) {
	E_ASSERT(domain != NULL);

	clear();

	std::string path, file;

	/* allow prefix to be NULL */
	if(prefix) {
		file = prefix;
		file += '/';
		file += domain;
	} else {
		file = domain;
	}

	file += CONFIG_FILE_SUFFIX;

	/* check first in system directories */
	if(locate_resource_sys(file.c_str(), path, true)) {
		sys_conf.reset(new Config);

		if(!sys_conf->load(path.c_str()))
			sys_conf.reset();
	}

	path.clear();

	/* now go to user directory */
	if(locate_resource_user(file.c_str(), path, true)) {
		user_conf.reset(new Config);

		if(!user_conf->load(path.c_str()))
			user_conf.reset();
	}

	return (sys_conf != NULL || user_conf != NULL);
}

bool Resource::save(const char* domain, const char* prefix) {
	E_ASSERT(domain != NULL);
	E_RETURN_VAL_IF_FAIL(user_conf != NULL, false);

	std::string path, file;

	if(prefix) {
		file = prefix;
		file += '/';
		file += domain;
	} else {
		file = domain;
	}

	file += CONFIG_FILE_SUFFIX;

	path = user_config_dir();
	path += '/';
	path += file;

	/* Create directory if necessary */
	std::string::size_type loc = 0, loc2 = 0;

	/* find last slash */
	while((loc2 = path.find('/', loc + 1)) != std::string::npos) 
		loc = loc2;

	std::string tmp = path.substr(0, loc);
	const char* dname = tmp.c_str();

	/* the directory of the user's settings is private to the user */
	std::error_code ec;
	if(std::filesystem::create_directories(dname, ec))
		std::filesystem::permissions(dname, std::filesystem::perms::owner_all, ec);
	else if(ec)
		return false;

	return user_conf->save(path.c_str());
}

void Resource::clear(void) {
	sys_conf.reset();
	user_conf.reset();
}

#define FETCH_STR_RESOURCE(section, key, ret, size, rt, get_func)         \
do {                                                                      \
	switch(rt) {                                                          \
		case RES_SYS_ONLY:                                                \
			if(sys_conf)                                                  \
				return sys_conf->get_func(section, key, ret, size);       \
			return false;                                                 \
		case RES_USER_ONLY:                                               \
			if(user_conf)                                                 \
				return user_conf->get_func(section, key, ret, size);      \
			return false;                                                 \
		case RES_SYS_FIRST:                                               \
			if(sys_conf && sys_conf->get_func(section, key, ret, size))   \
				return true;                                              \
			if(user_conf && user_conf->get_func(section, key, ret, size)) \
				return true;                                              \
			return false;                                                 \
		case RES_USER_FIRST:                                              \
			if(user_conf && user_conf->get_func(section, key, ret, size)) \
				return true;                                              \
			if(sys_conf && sys_conf->get_func(section, key, ret, size))   \
				return true;                                              \
			return false;                                                 \
		default:                                                          \
			E_ASSERT(0 && _("Unknown resource type"));                        \
	}                                                                     \
    /* never reached */                                                   \
	return false;                                                         \
} while(0)


bool Resource::get(const char* section, const char* key, char* ret, unsigned int size, ResourceType rt) {
	FETCH_STR_RESOURCE(section, key, ret, size, rt, get);
}

bool Resource::get_localized(const char* section, const char* key, char* ret, unsigned int size, ResourceType rt) {
	FETCH_STR_RESOURCE(section, key, ret, size, rt, get_localized);
}

bool Resource::get(const char* section, const char* key, std::string& ret, ResourceType rt) {
	const bool sys_first = rt == RES_SYS_FIRST;
	Config* first = sys_first ? sys_conf.get() : user_conf.get();
	Config* second = sys_first ? user_conf.get() : sys_conf.get();
	if(rt == RES_SYS_ONLY)
		return sys_conf && sys_conf->get(section, key, ret);
	if(rt == RES_USER_ONLY)
		return user_conf && user_conf->get(section, key, ret);
	return (first && first->get(section, key, ret)) || (second && second->get(section, key, ret));
}

#define FETCH_RESOURCE(section, key, ret, dfl, rt)                  \
do {                                                                \
	switch(rt) {                                                    \
		case RES_SYS_ONLY:                                          \
			if(sys_conf)                                            \
				return sys_conf->get(section, key, ret, dfl);       \
			ret = dfl;                                              \
			return false;                                           \
		case RES_USER_ONLY:                                         \
			if(user_conf)                                           \
				return user_conf->get(section, key, ret, dfl);      \
			ret = dfl;                                              \
			return false;                                           \
		case RES_SYS_FIRST:                                         \
			if(sys_conf && sys_conf->get(section, key, ret, dfl))   \
				return true;                                        \
			if(user_conf && user_conf->get(section, key, ret, dfl)) \
				return true;                                        \
			ret = dfl;                                              \
			return false;                                           \
		case RES_USER_FIRST:                                        \
			if(user_conf && user_conf->get(section, key, ret, dfl)) \
				return true;                                        \
			if(sys_conf && sys_conf->get(section, key, ret, dfl))   \
				return true;                                        \
			ret = dfl;                                              \
			return false;                                           \
		default:                                                    \
			E_ASSERT(0 && _("Unknown resource type"));                  \
	}                                                               \
    /* never reached */                                             \
	return false;                                                   \
} while(0)

bool Resource::get(const char* section, const char* key, bool& ret, bool dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

bool Resource::get(const char* section, const char* key, int& ret, int dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

bool Resource::get(const char* section, const char* key, float& ret, float dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

bool Resource::get(const char* section, const char* key, long& ret, long dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

bool Resource::get(const char* section, const char* key, double& ret, double dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

bool Resource::get(const char* section, const char* key, char& ret, char dfl, ResourceType rt) {
	FETCH_RESOURCE(section, key, ret, dfl, rt);
}

#define STORE_RESOURCE(section, key, val, store_func) \
do {                                                  \
	if(!user_conf)                                    \
		user_conf.reset(new Config);                  \
	user_conf->store_func(section, key, val);         \
} while(0)

void Resource::set(const char* section, const char* key, char* val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set(const char* section, const char* key, const char* val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set_localized(const char* section, const char* key, char* val) {
	STORE_RESOURCE(section, key, val, set_localized);
}

void Resource::set_localized(const char* section, const char* key, const char* val) {
	STORE_RESOURCE(section, key, val, set_localized);
}

void Resource::set(const char* section, const char* key, bool val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set(const char* section, const char* key, int val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set(const char* section, const char* key, long val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set(const char* section, const char* key, float val) {
	STORE_RESOURCE(section, key, val, set);
}

void Resource::set(const char* section, const char* key, double val) {
	STORE_RESOURCE(section, key, val, set);
}
		
std::string Resource::find_config(const char* domain, ResourceType r, const char* prefix) {
	E_ASSERT(domain != NULL);

	std::string n = domain;
	n += CONFIG_FILE_SUFFIX;

	return find_in_config_dir(n.c_str(), r, prefix);
}

std::string Resource::find_in_config_dir(const char* name, ResourceType r, const char* prefix) {
	E_ASSERT(name != NULL);

	std::string n;
	if(prefix) {
		n = prefix;
		n += '/';
		n += name;
	} else {
		n = name;
	}

	return locate_resource(n.c_str(), r, true);
}

std::string Resource::find_data(const char* name, ResourceType r, const char* prefix) {
	E_ASSERT(name != NULL);

	std::string n;
	if(prefix) {
		n = prefix;
		n += '/';
		n += name;
	} else {
		n = name;
	}

	return locate_resource(n.c_str(), r, false);
}

}
