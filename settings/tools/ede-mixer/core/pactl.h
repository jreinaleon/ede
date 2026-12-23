// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The sound server seen through pactl (PulseAudio, or PipeWire with pipewire-pulse). No window
// here: this is what the tests exercise.
#ifndef EDE_MIXER_PACTL_H
#define EDE_MIXER_PACTL_H

#include <optional>
#include <string>
#include <sys/types.h>
#include <vector>

namespace mixer {

constexpr long NORMAL_VOLUME = 65536;  // 100 %

enum class Kind { Output, Input, Playback, Recording };

struct Port {
	std::string name, description;
	bool available = true;
};

// A device (output, input) or the stream of an application (playback, recording)
struct Item {
	int index = -1;
	std::string name;         // devices: the name of the server
	std::string description;  // devices
	std::string application, media;  // streams
	bool muted = false;
	bool monitor = false;       // an input that only records an output
	std::vector<long> volumes;  // one per channel; empty: it has no volume to change
	std::vector<Port> ports;
	std::string active_port;
	int device = -1;  // streams: the index of the device used
};

// The output of "pactl list sinks|sources|sink-inputs|source-outputs" in English
std::vector<Item> parse_list(const std::string &text, Kind kind);

// The loudest channel, in per cent
int percent(const std::vector<long> &volumes);
// The volumes that make the loudest channel "value" per cent, keeping the balance of "shape"
std::vector<long> scaled(const std::vector<long> &shape, int value);

// What a line of "pactl subscribe" means to the window: true when the lists have to be read again
bool is_relevant_event(const std::string &line);

// Runs pactl with these arguments (no shell), with English messages and a time limit.
// Nothing: it is not installed, it failed or it did not answer in time.
std::optional<std::string> pactl(const std::vector<std::string> &arguments, int timeout_ms = 2000);
bool installed();

// "pactl subscribe": its events arrive through fd()
class Monitor {
public:
	~Monitor() { stop(); }
	bool start();
	void stop();
	int fd() const { return fd_; }
	// Reads what has arrived. changed: a relevant event is in it. False: the connection is lost.
	bool read(bool &changed);

private:
	int fd_ = -1;
	pid_t pid_ = -1;
	std::string buffer_;
};

}  // namespace mixer

#endif
