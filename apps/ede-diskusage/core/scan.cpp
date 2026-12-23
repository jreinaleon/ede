// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "scan.h"

#include <edelib/Handle.h>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace diskusage {
namespace {

struct Walk {
	Progress &progress;
	const Limits &limits;
	dev_t device;
	std::set<ino_t> linked;  // files with several names already counted (all on `device`)
	std::uint64_t unreadable = 0;
};

bool larger(const std::unique_ptr<Node> &a, const std::unique_ptr<Node> &b) {
	if (a->size != b->size) return a->size > b->size;
	return a->name < b->name;
}

void count(Walk &walk, std::uint64_t size) {
	walk.progress.entries.fetch_add(1, std::memory_order_relaxed);
	walk.progress.bytes.fetch_add(size, std::memory_order_relaxed);
}

void mark_unreadable(Walk &walk, Node &node) {
	if (!node.unreadable) walk.unreadable++;
	node.unreadable = true;
}

// `node` is a folder already open as `fd`
void walk_folder(Walk &walk, Node &node, edelib::UniqueFd fd, int depth) {
	const edelib::DirHandle dir(fdopendir(fd.get()));
	if (!dir) {
		mark_unreadable(walk, node);
		return;
	}
	fd.release();  // closedir() closes it from here on
	std::vector<std::unique_ptr<Node>> files;
	while (!walk.progress.cancel.load(std::memory_order_relaxed)) {
		errno = 0;
		const dirent *entry = readdir(dir.get());
		if (!entry) {
			if (errno != 0) mark_unreadable(walk, node);
			break;
		}
		const char *name = entry->d_name;
		if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) continue;
		struct stat st;
		if (fstatat(dirfd(dir.get()), name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
			if (errno != ENOENT) mark_unreadable(walk, node);  // gone meanwhile is fine
			continue;
		}
		auto child = std::make_unique<Node>();
		child->name = name;
		child->parent = &node;
		child->size = std::uint64_t(st.st_blocks) * 512;
		if (S_ISDIR(st.st_mode)) {
			child->kind = Kind::Folder;
			if (st.st_dev != walk.device) {
				child->kind = Kind::Mount;
				child->size = 0;
				count(walk, 0);
			} else {
				count(walk, child->size);
				edelib::UniqueFd inside(depth < walk.limits.depth
				    ? openat(dirfd(dir.get()), name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) : -1);
				if (!inside) mark_unreadable(walk, *child);
				else walk_folder(walk, *child, std::move(inside), depth + 1);
			}
			node.size += child->size;
			node.files += child->files;
			node.children.push_back(std::move(child));
		} else {
			// the other names of the same file take no space
			if (st.st_nlink > 1 && !walk.linked.insert(st.st_ino).second) child->size = 0;
			child->files = 1;
			count(walk, child->size);
			node.size += child->size;
			node.files++;
			files.push_back(std::move(child));
		}
	}

	std::sort(files.begin(), files.end(), larger);
	if (files.size() > walk.limits.files_per_folder + 1) {
		auto rest = std::make_unique<Node>();
		rest->kind = Kind::SmallFiles;
		rest->parent = &node;
		for (std::size_t i = walk.limits.files_per_folder; i < files.size(); i++) {
			rest->size += files[i]->size;
			rest->files++;
		}
		files.resize(walk.limits.files_per_folder);
		files.push_back(std::move(rest));
	}
	for (auto &file : files) node.children.push_back(std::move(file));
	std::sort(node.children.begin(), node.children.end(), larger);
	node.children.shrink_to_fit();
}

}  // namespace

Result scan(const std::string &path, Progress &progress, const Limits &limits) {
	Result result;
	// the chosen folder itself may be reached through a link
	edelib::UniqueFd fd(open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
	struct stat st;
	if (!fd || fstat(fd.get(), &st) != 0) {
		result.error = errno;
		return result;
	}
	auto root = std::make_unique<Node>();
	root->name = path;
	root->kind = Kind::Folder;
	root->size = std::uint64_t(st.st_blocks) * 512;
	Walk walk{progress, limits, st.st_dev, {}, 0};
	walk_folder(walk, *root, std::move(fd), 0);
	if (progress.cancel.load()) return result;
	result.unreadable = walk.unreadable;
	result.root = std::move(root);
	return result;
}

std::string path_of(const Node &node) {
	if (!node.parent) return node.name;
	std::string path = path_of(*node.parent);
	if (node.kind == Kind::SmallFiles) return path;
	if (path.empty() || path.back() != '/') path += '/';
	return path + node.name;
}

std::string printable(std::string_view text) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		const auto c = static_cast<unsigned char>(text[i]);
		std::size_t length = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
		if (length == 1) {
			out += c < 0x20 || c == 0x7f ? '?' : static_cast<char>(c);
			i++;
			continue;
		}
		std::uint32_t value = length ? c & (0x7f >> length) : 0;
		bool good = length && i + length <= text.size();
		for (std::size_t k = 1; good && k < length; k++) {
			const auto next = static_cast<unsigned char>(text[i + k]);
			good = (next & 0xc0) == 0x80;
			value = value << 6 | (next & 0x3f);
		}
		static constexpr std::uint32_t LEAST[] = {0, 0, 0x80, 0x800, 0x10000};
		good = good && value >= LEAST[length] && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff) &&
		       !(value >= 0x80 && value < 0xa0);
		if (good) {
			out.append(text.substr(i, length));
			i += length;
		} else {
			out += '?';
			i++;
		}
	}
	return out;
}

}  // namespace diskusage
