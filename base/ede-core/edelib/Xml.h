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

#ifndef __EDELIB_XML_H__
#define __EDELIB_XML_H__

#include "edelib-global.h"
#include <pugixml.hpp>

namespace edelib {

/**
 * \ingroup xml
 * Load an XML file into \e doc with pugixml. Unlike pugi::xml_document::load_file(), it accepts
 * the malformed declaration (<em>&lt;? xml ...?&gt;</em>) that old EDE configuration files have.
 * \e options are pugixml parse flags (for example pugi::parse_default | pugi::parse_trim_pcdata).
 * Returns false (and leaves \e doc empty) if the file can not be read or parsed.
 */
EDELIB_API bool xml_load_file(pugi::xml_document &doc, const char *path,
                              unsigned int options = pugi::parse_default);

/**
 * \ingroup xml
 * Save \e doc to \e path with tab indentation and an UTF-8 declaration. Returns false on error.
 */
EDELIB_API bool xml_save_file(const pugi::xml_document &doc, const char *path);

}

#endif
