// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * What udisks2 knows about removable drives. Shared by the program ede-removable-media and
 * the panel applet. No user texts here: each of the two translates in its own domain.
 */

#ifndef EDE_UDISKS_H
#define EDE_UDISKS_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace udisks {

inline constexpr const char *SERVICE    = "org.freedesktop.UDisks2";
inline constexpr const char *ROOT       = "/org/freedesktop/UDisks2";
inline constexpr const char *BLOCK      = "org.freedesktop.UDisks2.Block";
inline constexpr const char *FILESYSTEM = "org.freedesktop.UDisks2.Filesystem";
inline constexpr const char *ENCRYPTED  = "org.freedesktop.UDisks2.Encrypted";
inline constexpr const char *DRIVE      = "org.freedesktop.UDisks2.Drive";

/* every signal of udisks2: objects added and removed, properties changed */
inline constexpr const char *MATCH =
	"type='signal',sender='org.freedesktop.UDisks2',path_namespace='/org/freedesktop/UDisks2'";

/* the reply of GetManagedObjects */
typedef std::map<std::string, sdbus::Variant> Properties;
typedef std::map<std::string, Properties>     Interfaces;
typedef std::map<sdbus::ObjectPath, Interfaces> Objects;

/* one thing the user can open or remove: a filesystem, or an encrypted device still locked */
struct Volume {
	std::string   path;       /* block object */
	std::string   drive;      /* drive object */
	std::string   name;       /* label, else the drive's vendor and model, else the device */
	std::string   mountpoint; /* empty when not mounted */
	std::string   backing;    /* for an unlocked device: the encrypted block object below */
	std::uint64_t size = 0;
	bool          locked = false;  /* encrypted and not unlocked */
	bool          optical = false;
	bool          automount = false; /* udisks' HintAuto */
};

/* volumes of removable drives (USB, SD, optical), sorted by object path */
std::vector<Volume> volumes(const Objects &objects);

/* what has to be done to take a drive out */
struct Removal {
	std::vector<std::string> unmount; /* filesystem objects that are mounted */
	std::vector<std::string> lock;    /* encrypted objects that are unlocked */
	bool eject = false;
	bool power_off = false;
};

Removal removal(const Objects &objects, const std::string &drive);

}
#endif
