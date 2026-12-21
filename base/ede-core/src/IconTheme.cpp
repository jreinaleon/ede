/*
 *
 * Icon theme
 * Copyright (c) 2005-2014 edelib authors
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
#include <stdlib.h>
#include <edelib/IconTheme.h>
#include <edelib/Config.h>
#include <edelib/Util.h>
#include <edelib/StrUtil.h>
#include <filesystem>
#include <string_view>

#include <climits>
#include <cstdlib>
#include <cstring>

namespace edelib {

/* Mandatory alternative theme if icon is not found in specified one */
#define FALLBACK_THEME "hicolor"

/* in the order the Icon Theme Specification asks for */
static const char* icon_extensions[] = {
	".png",
	".svg",
	".xpm",
	0
};

enum IconDirType { ICON_DIR_FIXED, ICON_DIR_SCALABLE, ICON_DIR_THRESHOLD };

struct IconDirInfo {
	std::string path;
	int         size, min_size, max_size, threshold;
	IconDirType type;
	IconContext context;
	int         theme;   /* index of the theme (0 = the loaded one, then its parents) */
};

typedef std::list<std::string>                StrList;
typedef std::list<std::string>::iterator      StrListIter;

typedef std::list<IconDirInfo>           DirList;
typedef std::list<IconDirInfo>::iterator DirListIter;

struct IconThemePrivate {
	bool    info_loaded;
	std::string  curr_theme;
	std::string  curr_theme_stylized;
	std::string  curr_theme_descr;
	std::string  curr_theme_example;
	StrList theme_dirs;
	DirList dirlist;
	StrList loaded_themes;   /* every theme read, in lookup order; also stops inheritance loops */
};

static void list_append(StrList& from, StrList& to) {
	StrListIter it = from.begin(), ite = from.end();

	for(; it != ite; ++it)
		to.push_back(*it);
}

/*
 * Load base directories required from Theme specs in order as noted there. The order is:
 *  1. $HOME/.icons
 *  2. XDG_DATA_DIRS/icons
 *  3. /usr/share/pixmaps
 *  4. rest
 *
 * Note: init_base_dirs() should return paths ending with slashes
 */
static void init_base_dirs(StrList& dirs) {
	std::string path = dir_home();
	path += "/.icons/";
	dirs.push_back(path);

	path = user_data_dir();
	path += "/icons/";
	dirs.push_back(path);

	StrList xdg_data_dirs;
	system_data_dirs(xdg_data_dirs);

	StrListIter it = xdg_data_dirs.begin(), ite = xdg_data_dirs.end();

	for(; it != ite; ++it) {
		path = *it;
		path += "/icons/";
		dirs.push_back(path);
	}

	dirs.push_back("/usr/share/pixmaps/");
}

/* Icon Theme Specification: DirectoryMatchesSize() */
static bool dir_matches_size(const IconDirInfo &d, int sz) {
	switch(d.type) {
		case ICON_DIR_FIXED:    return d.size == sz;
		case ICON_DIR_SCALABLE: return d.min_size <= sz && sz <= d.max_size;
		default:                return d.size - d.threshold <= sz && sz <= d.size + d.threshold;
	}
}

/* Icon Theme Specification: DirectorySizeDistance() */
static int dir_size_distance(const IconDirInfo &d, int sz) {
	int lo, hi;

	switch(d.type) {
		case ICON_DIR_FIXED:    return abs(d.size - sz);
		case ICON_DIR_SCALABLE: lo = d.min_size; hi = d.max_size; break;
		default:                lo = d.size - d.threshold; hi = d.size + d.threshold; break;
	}

	if(sz < lo) return lo - sz;
	if(sz > hi) return sz - hi;
	return 0;
}

/* path of 'icon' in 'dir' with one of the known extensions (or as given), or empty */
static bool is_file(const std::string &path) {
	std::error_code ec;
	return std::filesystem::is_regular_file(path, ec);
}

static bool is_dir(const std::string &path) {
	std::error_code ec;
	return std::filesystem::is_directory(path, ec);
}

/* visible entries of a directory, with their full path, sorted by name; false if it cannot be read */
static bool list_dir(const std::string &dir, StrList &lst) {
	std::error_code ec;
	std::filesystem::directory_iterator it(dir, ec);
	if(ec)
		return false;

	lst.clear();
	for(const std::filesystem::directory_entry &e : it) {
		std::string name = e.path().filename().string();
		if(name[0] != '.')
			lst.push_back(dir + (dir.back() == '/' ? "" : "/") + name);
	}

	lst.sort();
	return true;
}

static std::string icon_in_dir(const std::string &dir, const char *icon, bool has_extension) {
	std::string ret;

	if(has_extension) {
		ret = dir + "/" + icon;
		return is_file(ret) ? ret : std::string();
	}

	for(int i = 0; icon_extensions[i]; i++) {
		ret = dir + "/" + icon + icon_extensions[i];
		if(is_file(ret))
			return ret;
	}

	return std::string();
}

static IconContext figure_context(const std::string& ctx) {
	/* mandatory ones */
	if(ctx == "Actions")
		return ICON_CONTEXT_ACTION;
	if(ctx == "Devices")
		return ICON_CONTEXT_DEVICE;
	if(ctx == "FileSystems")
		return ICON_CONTEXT_FILESYSTEM;
	if(ctx == "MimeTypes")
		return ICON_CONTEXT_MIMETYPE;

	/* kde addons */
	if(ctx == "Applications")
		return ICON_CONTEXT_APPLICATION;

	if(ctx == "Stock")
		return ICON_CONTEXT_STOCK;
	if(ctx == "Emblems")
		return ICON_CONTEXT_EMBLEM;
	if(ctx == "Misc")
		return ICON_CONTEXT_MISC;

	/* default */
	return ICON_CONTEXT_ANY;
}

/*
 * If given theme inherits one, all theme_dirs should be prescanned for 
 * that theme; that applies too if inherited inherits another, and etc.
 */
void IconTheme::load_theme(const char* name) {
	/* each theme once: themes can inherit each other (and hicolor is inherited by all) */
	for(const std::string &t : priv->loaded_themes)
		if(t == name) return;

	bool   found = false;
	std::string index_path;
	Config c;

	/*
	 * Lookup throught the icon_directories + theme name; if found, try to locate index.theme since it is
	 * indicator for theme name
	 */
	for(StrListIter it = priv->theme_dirs.begin(); it != priv->theme_dirs.end(); ++it) {
		index_path = *it;
		index_path += name;
		index_path += "/" "index.theme";

		if(c.load(index_path.c_str())) {
			found = true;
			break;
		}

		c.clear();
	}

	/* no 'index.theme' was found; we should quit */
	if(!found) return;

	int theme_index = (int)priv->loaded_themes.size();
	priv->loaded_themes.push_back(name);

	char *saved, *dirs = NULL;
	unsigned int dirs_len;

	if(!c.get_allocated("Icon Theme", "Directories", &dirs, dirs_len)) {
		E_WARNING(_("%s: bad: %s\n"), E_STRLOC, c.strerror());
		return;
	}

	/*
	 * The format of Directories key is: 'Directories = size1/type, size2/type, size3/type, etc.'
	 * Here is first splitted by ',' to get a list of keys that should be below Directories key;
	 * they usually have form:
	 *
	 * [size/type]
	 *   Context = xxx
	 *   Type = xxx
	 *   Threshold = xxx
	 *
	 * For now Threshold is ignored
	 */

	/* used to load theme info and Context/Inherits */
	char buf[1024];

	/* load theme informations */
	if(!priv->info_loaded) {
		if(c.get_localized("Icon Theme", "Name", buf, sizeof(buf)))
			priv->curr_theme_stylized = buf;

		if(c.get_localized("Icon Theme", "Comment", buf, sizeof(buf)))
			priv->curr_theme_descr = buf;

		if(c.get("Icon Theme", "Example", buf, sizeof(buf)))
			priv->curr_theme_example = buf;

		priv->info_loaded = true;
	}

	int         size, scale;
	IconContext context;
	std::string      theme_subdir_path;

	for(char *dl = strtok_r(dirs, ",", &saved); dl; dl = strtok_r(NULL, ",", &saved)) {
		/* remove spaces */
		str_trim(dl);

		c.get(dl, "Size", size, 0);
		if(size <= 0) continue;

		/* directories for HiDPI outputs (Scale = 2...) hold bigger images of the same nominal size */
		c.get(dl, "Scale", scale, 1);
		if(scale != 1) continue;

		IconDirInfo inf;
		inf.size = size;
		inf.theme = theme_index;
		c.get(dl, "MinSize", inf.min_size, size);
		c.get(dl, "MaxSize", inf.max_size, size);
		c.get(dl, "Threshold", inf.threshold, 2);

		inf.type = ICON_DIR_THRESHOLD;
		if(c.get(dl, "Type", buf, sizeof(buf))) {
			if(strcmp(buf, "Fixed") == 0)
				inf.type = ICON_DIR_FIXED;
			else if(strcmp(buf, "Scalable") == 0)
				inf.type = ICON_DIR_SCALABLE;
		}

		if(c.get(dl, "Context", buf, sizeof(buf)))
			context = figure_context(buf);
		else {
			/* 'Context' key not found */
			context = ICON_CONTEXT_ANY;
		}

		/* 
		 * Now, go through all theme directories and try to find subdirectory with 'Directories' values;
		 * if found, it will be considered as part of theme package with images and will be recorded.
		 *
		 * With this, when we have /usr/share/icons/foo/index.theme with '48x48/apps' but not
		 * /usr/share/icons/foo/48x48/apps, user can create e.g. ~/.icons/foo/48x48/apps and it will be considered
		 * as part of theme. At least pyxdg implementation does this too.
		 */
		for(StrListIter dit = priv->theme_dirs.begin(); dit != priv->theme_dirs.end(); ++dit) {
			theme_subdir_path = *dit;
			theme_subdir_path += name;
			theme_subdir_path += "/";
			theme_subdir_path += dl;

			if(is_dir(theme_subdir_path)) {
				inf.path = theme_subdir_path;
				inf.context = context;
				priv->dirlist.push_back(inf);
			}
		}
	}

	delete []dirs;
	
	/*
	 * Now try to read Inherits key which represent parents; if not found, default should be 'hicolor';
	 * this key can have multiple values, like:
	 *
	 * Inherits = theme1,theme2
	 *
	 * They all must be scanned :(
	 */
	if(c.get("Icon Theme", "Inherits", buf, sizeof(buf)))
		read_inherits(buf);


}

void IconTheme::read_inherits(const char* buf) {
	char *ptr, *parents = strndup(buf, 256);
	E_RETURN_IF_FAIL(parents != NULL);

	for(char *p = strtok_r(parents, ",", &ptr); p; p = strtok_r(NULL, ",", &ptr)) {
		str_trim(p);
		load_theme(p);
	}

	free(parents);
}

void IconTheme::load(const char* name) {
	E_ASSERT(name != NULL);

	if(priv)
		clear();

	priv = new IconThemePrivate;
	priv->info_loaded = false;
	priv->curr_theme = name;

	init_base_dirs(priv->theme_dirs);
	load_theme(name);

	/*
	 * Fallbacks, each read only once: EDE's own theme, so EDE specific icons (and the old names
	 * EDE uses) are still found with any other theme, then hicolor, the last fallback of every theme
	 */
	load_theme(IconTheme::ede_theme_name());
	load_theme(FALLBACK_THEME);
}

void IconTheme::clear(void) {
	if(!priv) return;

	delete priv;
	priv = NULL;
}

std::string IconTheme::find_icon(const char* icon, IconSizes sz, IconContext ctx) {
	E_ASSERT(priv != NULL && _("Did you call load() before this function?"));
	E_RETURN_VAL_IF_FAIL(priv->dirlist.size() > 0, "");

	bool has_extension = false;
	for(int i = 0; icon_extensions[i]; i++) {
		if(std::string_view(icon).ends_with(icon_extensions[i])) {
			has_extension = true;
			break;
		}
	}

	std::string ret;
	int nthemes = (int)priv->loaded_themes.size();

	/*
	 * Icon Theme Specification, FindIconHelper(): in each theme (the chosen one, then its parents),
	 * first a directory made for the requested size, then the closest size the theme has.
	 * ICON_CONTEXT_ANY means the context is ignored.
	 */
	for(int t = 0; t < nthemes; t++) {
		for(const IconDirInfo &d : priv->dirlist) {
			if(d.theme != t || !dir_matches_size(d, sz)) continue;
			if(ctx != ICON_CONTEXT_ANY && d.context != ctx) continue;

			ret = icon_in_dir(d.path, icon, has_extension);
			if(!ret.empty()) return ret;
		}

		std::string closest;
		int min_distance = INT_MAX;

		for(const IconDirInfo &d : priv->dirlist) {
			if(d.theme != t) continue;
			if(ctx != ICON_CONTEXT_ANY && d.context != ctx) continue;

			int dist = dir_size_distance(d, sz);
			if(dist >= min_distance) continue;

			ret = icon_in_dir(d.path, icon, has_extension);
			if(!ret.empty()) {
				closest = ret;
				min_distance = dist;
			}
		}

		if(!closest.empty()) return closest;
	}

	/* not in any theme: look in the base directories (e.g. /usr/share/pixmaps) */
	for(const std::string &base : priv->theme_dirs) {
		/* base directories already end with a separator */
		ret = icon_in_dir(base.substr(0, base.size() - 1), icon, has_extension);
		if(!ret.empty()) return ret;
	}

	return "";
}

const char* IconTheme::theme_name(void) const {
	E_RETURN_VAL_IF_FAIL(priv != NULL, NULL);

	if(priv->curr_theme.empty())
		return NULL;
	return priv->curr_theme.c_str();
}

const char* IconTheme::stylized_theme_name(void) const {
	E_RETURN_VAL_IF_FAIL(priv != NULL, NULL);

	if(priv->curr_theme_stylized.empty())
		return NULL;
	return priv->curr_theme_stylized.c_str();
}

const char* IconTheme::description(void) const {
	E_RETURN_VAL_IF_FAIL(priv != NULL, NULL);

	if(priv->curr_theme_descr.empty())
		return NULL;
	return priv->curr_theme_descr.c_str();
}

const char* IconTheme::example_icon(void) const {
	E_RETURN_VAL_IF_FAIL(priv != NULL, NULL);

	if(priv->curr_theme_example.empty())
		return NULL;
	return priv->curr_theme_example.c_str();
}

void IconTheme::query_icons(std::list<std::string>& lst, IconSizes sz, IconContext ctx) const {
	E_RETURN_IF_FAIL(priv != NULL);

	if(priv->dirlist.size() == 0)
		return;

	StrList content;
	DirListIter it = priv->dirlist.begin(), ite = priv->dirlist.end();

	for(; it != ite; ++it) {
		if(dir_matches_size(*it, sz) && ((*it).context == ctx || ctx == ICON_CONTEXT_ANY)) {
			if(list_dir(it->path, content))
				list_append(content, lst);
		}
	}
}

}
