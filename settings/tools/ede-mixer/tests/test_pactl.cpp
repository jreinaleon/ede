// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The reading of what pactl prints, and the arithmetic of the volumes. The texts are those of
// pactl 16 and 17, cut to the lines that matter and some that must be ignored.

#include "pactl.h"

#include <cstdio>

namespace {

int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("line %d: %s\n", __LINE__, #x); \
			failures++; \
		} \
	} while (0)

const char *SINKS =
    "Sink #55\n"
    "\tState: SUSPENDED\n"
    "\tName: alsa_output.pci-0000_00_05.0.analog-stereo\n"
    "\tDescription: Audio interno Est\xc3\xa9reo anal\xc3\xb3gico\n"
    "\tMute: yes\n"
    "\tVolume: front-left: 32768 /  50% / -18.06 dB,   front-right: 16384 /  25% / -36.12 dB\n"
    "\t        balance -0.50\n"
    "\tBase Volume: 65536 / 100% / 0.00 dB\n"
    "\tMonitor Source: alsa_output.pci-0000_00_05.0.analog-stereo.monitor\n"
    "\tProperties:\n"
    "\t\tdevice.description = \"Name: not this one\"\n"
    "\tPorts:\n"
    "\t\tanalog-output-lineout: Line Out (type: Line, priority: 9000, availability unknown)\n"
    "\t\tanalog-output-headphones: Headphones (front) (type: Headphones, priority: 9900, not available)\n"
    "\tActive Port: analog-output-lineout\n"
    "\tFormats:\n"
    "\t\tpcm\n"
    "\n"
    "Sink #56\n"
    "\tName: second\n"
    "\tMute: no\n"
    "\tVolume: mono: 65536 / 100% / 0.00 dB\n";

const char *INPUTS =
    "Sink Input #77\n"
    "\tDriver: PipeWire\n"
    "\tSink: 55\n"
    "\tMute: no\n"
    "\tVolume: front-left: 65536 / 100% / 0.00 dB,   front-right: 65536 / 100% / 0.00 dB\n"
    "\tProperties:\n"
    "\t\tmedia.name = \"A \\\"song\\\"\"\n"
    "\t\tapplication.name = \"Music: player\"\n";

const char *SOURCES =
    "Source #1\n\tName: x.monitor\n\tMonitor of Sink: x\n"
    "Source #2\n\tName: mic\n\tMonitor of Sink: n/a\n";

}  // namespace

int main() {
	using mixer::Kind;
	const auto sinks = mixer::parse_list(SINKS, Kind::Output);
	CHECK(sinks.size() == 2);
	if (sinks.size() == 2) {
		CHECK(sinks[0].index == 55);
		CHECK(sinks[0].name == "alsa_output.pci-0000_00_05.0.analog-stereo");
		CHECK(sinks[0].description == "Audio interno Est\xc3\xa9reo anal\xc3\xb3gico");
		CHECK(sinks[0].muted);
		CHECK((sinks[0].volumes == std::vector<long>{32768, 16384}));
		CHECK(sinks[0].ports.size() == 2);
		if (sinks[0].ports.size() == 2) {
			CHECK(sinks[0].ports[0].available);
			CHECK(sinks[0].ports[1].description == "Headphones (front)");
			CHECK(!sinks[0].ports[1].available);
		}
		CHECK(sinks[0].active_port == "analog-output-lineout");
		CHECK(!sinks[1].muted);
		CHECK(mixer::percent(sinks[1].volumes) == 100);
	}

	const auto streams = mixer::parse_list(INPUTS, Kind::Playback);
	CHECK(streams.size() == 1);
	if (!streams.empty()) {
		CHECK(streams[0].device == 55);
		CHECK(streams[0].application == "Music: player");
		CHECK(streams[0].media == "A \"song\"");
	}

	const auto sources = mixer::parse_list(SOURCES, Kind::Input);
	CHECK(sources.size() == 2 && sources[0].monitor && !sources[1].monitor);

	CHECK(mixer::parse_list("", Kind::Output).empty());
	CHECK(mixer::parse_list("Sink #x\n\tName: a\nrubbish\n\t\n\t\t", Kind::Output).empty());

	CHECK(mixer::percent({}) == 0);
	CHECK(mixer::percent({32768, 16384}) == 50);
	CHECK((mixer::scaled({32768, 16384}, 100) == std::vector<long>{65536, 32768}));
	CHECK((mixer::scaled({0, 0}, 50) == std::vector<long>{32768, 32768}));
	CHECK((mixer::scaled({100}, 150) == std::vector<long>{65536}));
	CHECK((mixer::scaled({100, 50}, 0) == std::vector<long>{0, 0}));

	CHECK(mixer::is_relevant_event("Event 'change' on sink #55"));
	CHECK(mixer::is_relevant_event("Event 'new' on sink-input #7"));
	CHECK(mixer::is_relevant_event("Event 'change' on server #0"));
	CHECK(!mixer::is_relevant_event("Event 'new' on client #9"));
	CHECK(!mixer::is_relevant_event("garbage"));

	if (failures) std::printf("%d failures\n", failures);
	return failures ? 1 : 0;
}
