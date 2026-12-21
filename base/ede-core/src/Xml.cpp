/*
 * XML helpers on top of pugixml
 * Copyright (c) 2026 edelib authors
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
#include <fstream>
#include <sstream>
#include <string>

#include <edelib/Xml.h>
#include <edelib/Debug.h>

namespace edelib {

bool xml_load_file(pugi::xml_document &doc, const char *path, unsigned int options) {
	E_RETURN_VAL_IF_FAIL(path != NULL, false);

	std::ifstream in(path, std::ios::binary);
	if(!in) return false;

	std::stringstream ss;
	ss << in.rdbuf();
	std::string text = ss.str();

	/* old EDE files start with "<? xml": TinyXML took it, pugixml (rightly) does not */
	size_t pos = text.find_first_not_of(" \t\r\n");
	if(pos != std::string::npos && text.compare(pos, 6, "<? xml") == 0)
		text.erase(pos + 2, 1);

	pugi::xml_parse_result r = doc.load_buffer(text.data(), text.size(), options);
	if(!r) {
		E_WARNING(_("%s: %s: %s (offset %ld)\n"), E_STRLOC, path, r.description(), (long)r.offset);
		doc.reset();
		return false;
	}

	return true;
}

bool xml_save_file(const pugi::xml_document &doc, const char *path) {
	E_RETURN_VAL_IF_FAIL(path != NULL, false);
	return doc.save_file(path, "\t", pugi::format_default, pugi::encoding_utf8);
}

}
