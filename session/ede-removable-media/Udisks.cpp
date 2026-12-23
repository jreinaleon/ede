// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Udisks.h"

#include <algorithm>

namespace udisks {

namespace {

const Properties *interface(const Objects &objects, const std::string &path, const char *name) {
	for(const auto &[p, ifaces] : objects) {
		if(p != path) continue;
		auto it = ifaces.find(name);
		return it == ifaces.end() ? nullptr : &it->second;
	}
	return nullptr;
}

/* a property, or \p fallback when it is missing or of another type */
template <typename T>
T get(const Properties *props, const char *name, T fallback = T{}) {
	if(!props) return fallback;
	auto it = props->find(name);
	if(it == props->end() || !it->second.containsValueOfType<T>()) return fallback;
	return it->second.get<T>();
}

std::string object(const Properties *props, const char *name) {
	std::string p = get<sdbus::ObjectPath>(props, name);
	return p == "/" ? std::string() : p;
}

/* udisks sends file names as byte arrays that end in a NUL */
std::string bytes(const std::vector<std::uint8_t> &b) {
	std::string s(b.begin(), b.end());
	s.erase(std::min(s.find('\0'), s.size()));
	return s;
}

std::string mountpoint(const Properties *fs) {
	auto points = get<std::vector<std::vector<std::uint8_t>>>(fs, "MountPoints");
	return points.empty() ? std::string() : bytes(points.front());
}

/* the encrypted block object below \p block, or "" */
std::string backing_of(const Objects &objects, const std::string &block) {
	return object(interface(objects, block, BLOCK), "CryptoBackingDevice");
}

/* the drive of a block object; an unlocked device has the one of the device below */
std::string drive_of(const Objects &objects, const std::string &block) {
	std::string backing = backing_of(objects, block);
	return object(interface(objects, backing.empty() ? block : backing, BLOCK), "Drive");
}

bool removable_drive(const Properties *drive) {
	if(!drive) return false;
	std::string bus = get<std::string>(drive, "ConnectionBus");
	return get<bool>(drive, "Removable") || get<bool>(drive, "MediaRemovable") || bus == "usb" || bus == "sdio";
}

std::string trimmed(std::string s) {
	while(!s.empty() && s.back() == ' ') s.pop_back();
	s.erase(0, std::min(s.find_first_not_of(' '), s.size()));
	return s;
}

std::string name_of(const Properties *block, const Properties *drive) {
	std::string label = trimmed(get<std::string>(block, "IdLabel"));
	if(!label.empty()) return label;

	std::string model = trimmed(trimmed(get<std::string>(drive, "Vendor")) + " " + get<std::string>(drive, "Model"));
	if(!model.empty()) return model;

	std::string dev = bytes(get<std::vector<std::uint8_t>>(block, "PreferredDevice"));
	return dev.substr(dev.find_last_of('/') + 1);
}

} // namespace

std::vector<Volume> volumes(const Objects &objects) {
	std::vector<Volume> ret;

	for(const auto &[path, ifaces] : objects) {
		const Properties *block = interface(objects, path, BLOCK);
		if(!block || get<bool>(block, "HintIgnore")) continue;

		Volume v;
		v.path    = path;
		v.backing = backing_of(objects, path);

		/* the hints and the drive of an unlocked device are those of the device below */
		const Properties *base = v.backing.empty() ? block : interface(objects, v.backing, BLOCK);
		if(!base || get<bool>(base, "HintSystem") || get<bool>(base, "HintIgnore")) continue;

		v.drive = object(base, "Drive");
		const Properties *drive = interface(objects, v.drive, DRIVE);
		if(!removable_drive(drive)) continue;

		const Properties *fs = interface(objects, path, FILESYSTEM);
		if(!fs) {
			if(!interface(objects, path, ENCRYPTED)) continue;

			/* unlocked already: the filesystem on top stands for it */
			bool unlocked = false;
			for(const auto &other : objects)
				if(backing_of(objects, other.first) == v.path) unlocked = true;
			if(unlocked) continue;
			v.locked = true;
		}

		v.name       = name_of(block, drive);
		v.mountpoint = mountpoint(fs);
		v.size       = get<std::uint64_t>(block, "Size");
		v.optical    = get<bool>(drive, "Optical");
		v.automount  = get<bool>(base, "HintAuto");
		ret.push_back(std::move(v));
	}

	return ret;
}

Removal removal(const Objects &objects, const std::string &drive) {
	Removal r;
	if(drive.empty()) return r;

	/* every block of the drive, hidden ones too: any mounted one keeps it busy */
	for(const auto &[path, ifaces] : objects) {
		if(drive_of(objects, path) != drive) continue;

		if(!mountpoint(interface(objects, path, FILESYSTEM)).empty())
			r.unmount.push_back(path);

		std::string backing = backing_of(objects, path);
		if(!backing.empty())
			r.lock.push_back(backing);
	}

	const Properties *d = interface(objects, drive, DRIVE);
	r.eject = get<bool>(d, "Ejectable");
	/* an optical drive only gives the disc back: powering it off would take the drive away */
	r.power_off = get<bool>(d, "CanPowerOff") && !get<bool>(d, "Optical");
	return r;
}

} // namespace udisks
