// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The address book: a CSV file "name,address" (the CSV of ede-office-core).
#ifndef EDE_MAIL_CONTACTS_H
#define EDE_MAIL_CONTACTS_H

#include <string>
#include <vector>

namespace mail {

struct Contact {
	std::string name, address;
};

std::vector<Contact> load_contacts(const std::string &path);
// Adds the addresses that are not there yet; the rest of the file is kept
bool remember_contacts(const std::string &path, const std::vector<Contact> &contacts);

}  // namespace mail

#endif
