// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sending a message by SMTP, with libcurl. It blocks, with a time limit.
#ifndef EDE_MAIL_SMTP_H
#define EDE_MAIL_SMTP_H

#include "account.h"

#include <string>
#include <vector>

namespace mail {

bool send_message(const Server &server, const std::string &password, const std::string &from,
                  const std::vector<std::string> &recipients, const std::string &message, std::string &error);

}  // namespace mail

#endif
