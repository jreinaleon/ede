// SPDX-FileCopyrightText: 2009 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Etip, show some tips!
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2009 EDE Authors.
 *
 * This program is licensed under the terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for the details.
 */

#include <edelib/Handle.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <ctype.h>
#include <stdio.h>

#ifdef __FreeBSD__
# include <sys/types.h> /* FreeBSD keeps off_t here */
#endif

#include "Fortune.h"

struct FortuneFile {
	edelib::FileHandle str_file;
	edelib::FileHandle dat_file;
	StrFile data;
};

FortuneFile* fortune_open(const char* str_path, const char* dat_path) {
	edelib::FileHandle sp(fopen(str_path, "re"));
	if(!sp)
		return NULL;

	edelib::FileHandle dp(fopen(dat_path, "re"));
	if(!dp)
		return NULL;

	auto f = std::make_unique<FortuneFile>();
	f->str_file = std::move(sp);
	f->dat_file = std::move(dp);

	if(fread((char*)&f->data, sizeof(StrFile), 1, f->dat_file.get()) != 1) {
		return NULL;
	}

	f->data.str_version = ntohl(f->data.str_version);
	f->data.str_numstr = ntohl(f->data.str_numstr);
	f->data.str_longlen = ntohl(f->data.str_longlen);
	f->data.str_shortlen = ntohl(f->data.str_shortlen);
	f->data.str_flags = ntohl(f->data.str_flags);

	return f.release(); /* until fortune_close() */
}

void fortune_close(FortuneFile* f) {
	const std::unique_ptr<FortuneFile> owned(f);
}

unsigned int fortune_num_items(FortuneFile* f) {
	return f->data.str_numstr; 
}

bool fortune_get(FortuneFile* f, unsigned int num, std::string& ret) {
	if(num >= fortune_num_items(f))
		return false;

	/*
	 * read position from .dat file; ede-tip-compiler writes each offset as a 32-bit value in
	 * network byte order, so off_t (64-bit) would read the wrong slot
	 */
	uint32_t seek_pts[2];

	fseek(f->dat_file.get(), (long)(sizeof(StrFile) + num * sizeof(seek_pts[0])), 0);
	if(fread(seek_pts, sizeof(seek_pts), 1, f->dat_file.get()) != 1)
		return false;

	seek_pts[0] = ntohl(seek_pts[0]);
	seek_pts[1] = ntohl(seek_pts[1]);

	// now jump to that position in string file
	fseek(f->str_file.get(), (long)seek_pts[0], 0);

	char buff[1024];
	char* p;
	char ch;

	ret.clear();

	while(fgets((char*)buff, sizeof(buff), f->str_file.get()) != NULL && !STR_ENDSTRING(buff, f->data)) {
		if(f->data.str_flags & STR_ROTATED) {
			for(p = buff; (ch = *p); p++) {
				if(isupper(ch))
					*p = 'A' + (ch - 'A' + 13) % 26;
				else if(islower(ch))
					*p = 'a' + (ch - 'a' + 13) % 26;
			}
		}

		ret += buff;
	}

	return true;
}
