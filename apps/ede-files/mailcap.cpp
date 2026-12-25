/*
 *
 * ede-files - EDE File Manager
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2007 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

// References:
// [1] Mutt documentation, chapter on mailcap
// http://www.mutt.org/doc/manual/manual-5.html
// [2] RFC 1524
// http://www.faqs.org/rfcs/rfc1524.html

#include <unistd.h>
#include "mailcap.h"

#include <string>
#include <list>
#include <edelib/Util.h>
#include <edelib/Run.h>
#include <edelib/StrUtil.h>

#include <cstdio>
#include <fstream>
#include <sstream>

// See: [2] Appendix A

// FIXME: use the terminal of the preferred applications
#define TERMINAL "ede-terminal"

using namespace edelib;		// this drastically shortened the code...

struct mime_db_struct {
	std::string type;
	std::string viewcmd;
	std::string createcmd;
	std::string editcmd;
	std::string printcmd;
	bool copiousoutput;
	bool needsterminal;
};

// database of parsed mimetypes
std::list< mime_db_struct > mime_db;

// flag to know if we should call read_files()
bool files_read = false;

// Expand various macros in mailcap command spec and prevent
// certain security issues

std::string mailcap_sanitize(const std::string& cmd, const std::string& type)
{
	std::string s(cmd);
	for (const char* quoted : {"'%s'", "\"%s\""})
		for (auto at = s.find(quoted); at != std::string::npos; at = s.find(quoted, at))
			s.replace(at, 4, "%s");

	// no %s, file should be piped to stdin
	std::size_t k = s.find("%s");
	if (k == std::string::npos) {
		s = std::string("cat '%s' | ") + cmd;
	} else {
		// replace %s with '%s' (see: [1])
		while (k != std::string::npos) {
			s = s.substr(0, k) + "'%s'" + s.substr(k + 2);
			k = s.find("%s", k + 2);
		}
	}

	// replace %t with mimetype
	k = s.find("%t");
	while (k != std::string::npos) {
		s = s.substr(0, k) + type + s.substr(k + 2);
		k = s.find("%t", k + 1);
	}
	// we don't know the charset
	k = s.find("%{charset}");
	while (k != std::string::npos) {
		s = s.substr(0, k) + "us-ascii" + s.substr(k + 10);
		k = s.find("%{charset}", k + 1);
	}
	// ignore other mutt specific codes
	k = s.find("%{");
	while (k != std::string::npos) {
		s = s.substr(0, k) + s.substr(k + 2);
		k = s.find("}", k);	// there has to be a closing brace...
		if (k != std::string::npos)
			s = s.substr(0, k) + s.substr(k + 1);
		k = s.find("%{", k + 1);
	}
	return s;
}

// Read contents of mailcap file

void read_files()
{
	// The user's own files only, and the first that exists: the system ones use shell
	// syntax and "test=" fields, which are not supported here.
	std::string mailcap = user_config_dir() + "/ede/mailcap";
	if (access(mailcap.c_str(), F_OK) != 0)
		mailcap = dir_home() + "/.mailcap";

	std::ifstream in(mailcap);
	std::string line;
	while (std::getline(in, line)) {
		str_trim(line);
		if (line.starts_with('#'))
			continue;	//comment
		if (line.size() < 2)
			continue;	//empty line

		// Multiline
		std::string next;
		while (line.ends_with('\\') && std::getline(in, next)) {
			line.pop_back();
			line += str_trim(next);
		}

		// Parse line
		std::istringstream fields(line);
		std::string field;
		std::getline(fields, field, ';');
		mime_db_struct parsed;
		parsed.type = str_trim(field);

		// Command for viewing file
		if (!std::getline(fields, field, ';'))
			continue;	// no view cmd in line!?
		parsed.viewcmd =
		    mailcap_sanitize(str_trim(field), parsed.type);

		// Other mailcap parameters...
		parsed.copiousoutput = parsed.needsterminal =
		    false;
		while (std::getline(fields, field, ';')) {
			str_trim(field);
			if (field == "copiousoutput")
				parsed.copiousoutput = true;
			else if (field == "needsterminal")
				parsed.needsterminal = true;
			else if (field.starts_with("compose="))
				parsed.createcmd = mailcap_sanitize(field.substr(8), parsed.type);
			else if (field.starts_with("print="))
				parsed.printcmd = mailcap_sanitize(field.substr(6), parsed.type);
			else if (field.starts_with("edit="))
				parsed.editcmd = mailcap_sanitize(field.substr(5), parsed.type);
			// We ignore other parameters
		}
		mime_db.push_back(parsed);
	}
	files_read = true;
}

// Helper function for searching mime_db

std::list< mime_db_struct >::iterator find_type(const char *type)
{
	std::list< mime_db_struct >::iterator it = mime_db.begin(), it_end =
	    mime_db.end();
	for (; it != it_end; ++it)
		if ((*it).type == type)
			return it;

	it = mime_db.begin();
	for (; it != it_end; ++it) {
		std::string s((*it).type);
		if (s.ends_with('*')
		    && strncmp(type, s.c_str(), s.length() - 1) == 0)
			return it;
	}
	return mime_db.end();
}

// A command that runs in a terminal. The file is an argument of the shell ("$1"), so that
// its name is never read as part of the script.

static std::string in_terminal(std::string script, bool page)
{
	for (auto at = script.find("'%s'"); at != std::string::npos; at = script.find("'%s'", at))
		script.replace(at, 4, "\"$1\"");
	if (page)
		script += " | less";
	std::string quoted;
	for (char c : script) {
		if (c == '"' || c == '\\')
			quoted += '\\';
		quoted += c;
	}
	return std::string(TERMINAL " -e sh -c \"") + quoted + "\" sh '%s'";
}

// Command for performing given action on files of given type

const char *mailcap_opener(const char *type, MailcapAction action)
{
	static std::string command;
	if (!files_read)
		read_files();
	std::list< mime_db_struct >::iterator it = find_type(type);
	if (it == mime_db.end())
		return 0;

	if (action == MAILCAP_VIEW) {
		const char *c = (*it).viewcmd.c_str();
		if (!(*it).copiousoutput && !(*it).needsterminal)
			return c;
		command = in_terminal((*it).viewcmd, (*it).copiousoutput);
		return command.c_str();
	}

	else if (action == MAILCAP_CREATE)
		return (*it).createcmd.c_str();
	else if (action == MAILCAP_EDIT)
		return (*it).editcmd.c_str();
	else if (action == MAILCAP_PRINT)
		return (*it).printcmd.c_str();
	else
		return 0;
}

// List of actions available for given type

int mailcap_actions(const char *type)
{
	if (!files_read)
		read_files();
	std::list< mime_db_struct >::iterator it = find_type(type);
	if (it == mime_db.end())
		return 0;
	int result = 0;
	if ((*it).viewcmd != "")
		result += MAILCAP_VIEW;
	if ((*it).createcmd != "")
		result += MAILCAP_CREATE;
	if ((*it).editcmd != "")
		result += MAILCAP_EDIT;
	if ((*it).printcmd != "")
		result += MAILCAP_PRINT;
	return result;
}

// The command of mailcap_opener() for one file: each %s, quoted or not, becomes the path
// as a single word

std::string mailcap_command(const std::string& opener, const std::string& path)
{
	const std::string word = edelib::shell_quote(path.c_str());
	std::string out = opener;
	for (auto at = out.find("%s"); at != std::string::npos; at = out.find("%s", at)) {
		std::size_t from = at, length = 2;
		if (at > 0 && at + 2 < out.size() && out[at - 1] == out[at + 2] && (out[at - 1] == '\'' || out[at - 1] == '"')) {
			from--;
			length = 4;
		}
		out.replace(from, length, word);
		at = from + word.size();
	}
	return out;
}

// Add a new opener for given type
// NOTE: This will be written in EDE-specific location. If EDE-specific
// mailcap file doesn't exist, it will be created and existing mimetypes
// will be added. Thus, users of EDE will get a new type in addition to
// old ones, however other applications will not.

void mailcap_add_type(const char *type, const char *opener)
{
	// Find old type, edit if it exists
	std::list< mime_db_struct >::iterator it = find_type(type);
	if (it != mime_db.end()) {
		(*it).viewcmd = opener;
		(*it).viewcmd += " '%s'";
		(*it).copiousoutput = (*it).needsterminal = false;
	} else {
		mime_db_struct newtype;
		newtype.type = type;
		newtype.viewcmd = opener;
		newtype.viewcmd += " '%s'";
		newtype.createcmd = "";
		newtype.editcmd = "";
		newtype.printcmd = "";
		newtype.copiousoutput = false;
		newtype.needsterminal = false;
		mime_db.push_back(newtype);
	}

	// Write mime_db contents to file
	std::string ede_mailcap =
	    user_config_dir() +
	    "/" "ede" "/" "mailcap";
	std::ofstream out(ede_mailcap);
	for (const mime_db_struct& entry : mime_db) {
		out << entry.type << "; " << entry.viewcmd;
		if (!entry.createcmd.empty())
			out << "; compose=" << entry.createcmd;
		if (!entry.editcmd.empty())
			out << "; edit=" << entry.editcmd;
		if (!entry.printcmd.empty())
			out << "; print=" << entry.printcmd;
		if (entry.needsterminal)
			out << "; needsterminal";
		if (entry.copiousoutput)
			out << "; copiousoutput";
		out << '\n';
	}
}
