// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Searching files with plocate (its index) or find (the disk itself), with no window.
// No shell is involved: every word of the user is one argument.

#ifndef EDE_FIND_H
#define EDE_FIND_H

#include <cstdint>
#include <string>
#include <vector>

#include <sys/types.h>

#include <edelib/Handle.h>

namespace find {

enum class Type { ANY, FILES, FOLDERS };

struct Query {
	std::string name;    // part of the name, or a pattern with * and ?; empty is every name
	std::string text;    // text the file contains; empty is any content
	std::string folder;  // where to look, an absolute path
	Type type = Type::ANY;
	int days = 0;  // modified in the last N days; 0 is any time
	bool match_case = false;
	bool hidden = false;  // look at hidden files and inside hidden folders
	bool index = false;   // ask plocate instead of walking the disk
};

struct Entry {
	std::string path;
	std::uint64_t size = 0;
	std::int64_t modified = 0;
	bool folder = false;
};

// The pattern for the name, as find and plocate read it: * and ? are wildcards, the rest is
// literal, and a name with no wildcard matches any part
std::string name_pattern(const std::string &name);

// plocate holds only names: it cannot look into files or list every file
bool index_can_answer(const Query &query);

std::vector<std::string> command(const Query &query, const std::string &program);

// Whether a path of the output is a result: it exists and fits what plocate was not asked
// (folder, hidden, type, date). Fills `entry`.
bool accept(const Query &query, const std::string &path, std::int64_t now, Entry &entry);

// text from the disk as safe UTF-8 on one line
std::string printable(const std::string &text);

// A search under way. The program is started without waiting; poll() reads what there is.
class Search {
public:
	Search() = default;
	~Search();
	Search(const Search &) = delete;
	Search &operator=(const Search &) = delete;

	bool start(const Query &query, const std::string &program);
	bool running() const { return pid_ > 0; }
	// Appends the new results. True when the search has ended.
	bool poll(std::vector<Entry> &found);
	void stop();
	// messages of the program: folders that cannot be read, a missing index...
	std::uint64_t problems() const { return problems_; }
	const std::string &first_problem() const { return first_problem_; }
	// false when the program failed and said nothing useful
	bool failed() const { return failed_; }

private:
	void take(std::vector<Entry> &found);
	void close_pipes();

	Query query_;
	pid_t pid_ = -1;
	edelib::UniqueFd out_, err_;
	std::string pending_, errors_, first_problem_;
	std::uint64_t problems_ = 0;
	bool failed_ = false;
};

}  // namespace find

#endif
