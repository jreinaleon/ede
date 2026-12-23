// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * A password in the clipboard, through `wl-copy --sensitive --foreground`: clipboard
 * histories do not keep it, and ending the program takes it out again, but only if nothing
 * else has been copied meanwhile (then wl-copy has ended by itself).
 */
#ifndef EDE_PASSWORDS_CLIP_H
#define EDE_PASSWORDS_CLIP_H

#include <string>
#include <sys/types.h>

namespace keys {

class Clipboard {
public:
	Clipboard() = default;
	Clipboard(const Clipboard &) = delete;
	Clipboard &operator=(const Clipboard &) = delete;
	~Clipboard() { clear(); }

	// false: there is no wl-copy
	static bool available();
	bool copy(const std::string &text, bool sensitive);
	bool holds();  // what was copied is still there
	void clear();
	// false: this wl-copy (before 2.3) can't mark a text as sensitive
	static bool can_mark_sensitive();

private:
	pid_t pid_ = -1;
};

}  // namespace keys
#endif
