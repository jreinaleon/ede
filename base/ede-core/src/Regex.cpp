/*
 *
 * Regex class
 * Copyright (c) 2007-2009 edelib authors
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

/*
 * This implementation uses the system PCRE2 library (libpcre2-8).
 * The public interface and the return values of match() are the same
 * as with the old bundled PCRE 5.0.
 */

#include <string.h>
#include <stdio.h>

#include <edelib/Regex.h>
#include <edelib/Debug.h>

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

namespace edelib {

struct RegexData {
	pcre2_code*       ppattern;
	pcre2_match_data* mdata;
	std::string       error;
};

static void free_pattern(RegexData* d) {
	if(d->mdata) {
		pcre2_match_data_free(d->mdata);
		d->mdata = 0;
	}

	if(d->ppattern) {
		pcre2_code_free(d->ppattern);
		d->ppattern = 0;
	}
}

static uint32_t convert_match_mode(int match_mode) {
	if(match_mode == 0)
		return 0;

	uint32_t mode = 0;

	if(match_mode & RX_MATCH_ANCHORED)
		mode |= PCRE2_ANCHORED;
	if(match_mode & RX_MATCH_NOTBOL)
		mode |= PCRE2_NOTBOL;
	if(match_mode & RX_MATCH_NOTEOL)
		mode |= PCRE2_NOTEOL;
	if(match_mode & RX_MATCH_NOTEMPTY)
		mode |= PCRE2_NOTEMPTY;

	return mode;
}

Regex::Regex() : data(0) { }

Regex::~Regex() {
	if(data) {
		free_pattern(data);
		delete data;
	}
}

bool Regex::compile(const char* pattern, int m) {
	E_ASSERT(pattern != NULL);

	if(!data) {
		data = new RegexData;
		data->ppattern = 0;
		data->mdata = 0;
	} else {
		free_pattern(data);
	}

	uint32_t mode = 0;

	if(m & RX_EXTENDED)
		mode |= PCRE2_EXTENDED;
	if(m & RX_CASELESS)
		mode |= PCRE2_CASELESS;
	if(m & RX_DOLLAR_ENDONLY)
		mode |= PCRE2_DOLLAR_ENDONLY;
	if(m & RX_DOTALL)
		mode |= PCRE2_DOTALL;
	if(m & RX_MULTILINE)
		mode |= PCRE2_MULTILINE;
	if(m & RX_UNGREEDY)
		mode |= PCRE2_UNGREEDY;

	int        errcode;
	PCRE2_SIZE erroffset;

	data->ppattern = pcre2_compile((PCRE2_SPTR)pattern, PCRE2_ZERO_TERMINATED, mode, &errcode, &erroffset, NULL);

	if(data->ppattern == NULL) {
		PCRE2_UCHAR buf[256];

		if(pcre2_get_error_message(errcode, buf, sizeof(buf)) < 0)
			data->error = "unknown regular expression error";
		else
			data->error = (const char*)buf;

		return false;
	}

	/* the match data is sized from the pattern, so there is no fixed limit on sub expressions */
	data->mdata = pcre2_match_data_create_from_pattern(data->ppattern, NULL);

	if(data->mdata == NULL) {
		free_pattern(data);
		data->error = "out of memory";
		return false;
	}

	data->error.clear();
	return true;
}

Regex::operator bool(void) const {
	return (data != NULL && data->ppattern != NULL);
}

int Regex::match(const char* str, int match_mode, int start, int len, MatchVec* matches) {
	E_ASSERT(data != NULL && "Did you run compile() first?");
	E_ASSERT(str  != NULL);

	E_RETURN_VAL_IF_FAIL(data->ppattern != NULL, -1);

	if(len < 0)
		len = strlen(str);

	uint32_t mode = convert_match_mode(match_mode);
	int ret = pcre2_match(data->ppattern, (PCRE2_SPTR)str, (PCRE2_SIZE)len, (PCRE2_SIZE)start, mode, data->mdata, NULL);

	if(ret < 1)
		return ret;

	if(matches) {
		PCRE2_SIZE* ovector = pcre2_get_ovector_pointer(data->mdata);
		RegexMatch m;

		for(int i = 0; i < ret; i++) {
			if(ovector[i * 2] == PCRE2_UNSET) {
				/* sub expression that did not take part in the match, same values as the old PCRE gave */
				m.offset = -1;
				m.length = 0;
			} else {
				m.offset = (int)ovector[i * 2];
				m.length = (int)(ovector[i * 2 + 1] - ovector[i * 2]);
			}

			matches->push_back(m);
		}
	}

	return ret;
}

int Regex::split(const char* str, std::list<std::string>& ls, int match_mode) {
	MatchVec matches;
	MatchVec::iterator it;
	std::string   s;
	int      ret;
	int      len = strlen(str);
	/*
	 * ppos is used to protect loop against nasty expressions which could put it to infinity 
	 * (eg. '[a-zA-Z]*' on 'abc 234 abc') -10 is random value since search() return -2 >=
	 */
	int      pos = 0, ppos = -10;

	while(1) {
		matches.clear();

		ret = match(str, match_mode, pos, len, &matches);
		if(ret < 1) {
			/* pick up the last match */
			if(pos > 0) {
				s.assign(&str[pos]);
				ls.push_back(s);
			}

			break;
		}

		if(ppos == pos)
			break;
		else
			ppos = pos;

		/* now pickup the first mach because it is the full match */
		it = matches.begin();

		/* should never happen, but you never know */
		if((*it).offset < pos) {
			E_WARNING(E_STRLOC ": Unable to correctly calculate length of the match (%i %i)\n", (*it).offset, pos);
			continue;
		}

		s.assign(&str[pos], (*it).offset - pos);
		ls.push_back(s);

		pos = (*it).offset + (*it).length;
	}

	return ls.size();
}

const char* Regex::strerror(void) const {
	E_ASSERT(data != NULL && "Did you run compile() first?");
	return data->error.c_str();
}

}
