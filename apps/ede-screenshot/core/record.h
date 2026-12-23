// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What recording needs without a window: the command of wf-recorder, the name of the video and
// the lock that says which ede-screenshot is recording, so that a key can stop it.

#pragma once

#include <ctime>
#include <string>
#include <sys/types.h>
#include <vector>

namespace shot {

// A rectangle that valid_geometry() accepts with its size rounded down to even numbers, as
// the usual video format needs. Empty if it is not one or nothing is left.
std::string even_geometry(const std::string &text);

// The command that records into `file`. An empty geometry: the whole screen. `sound` false:
// no sound; otherwise the PulseAudio source `source`, the default one (the microphone) if empty.
std::vector<std::string> recorder_command(const std::string &file, const std::string &geometry,
                                          bool sound, const std::string &source);

// "DIR/Recording_2026-12-23_09-05-00.mp4", with "_2" and so on if it already exists
std::string video_path(const std::string &dir, std::time_t when);

// "1:05" or "1:00:05"
std::string elapsed(long seconds);

// Held while recording: the descriptor of the lock, with this process's id in the file, or -1
// if another process holds it. Closing it releases it.
int lock_recording(const std::string &path);

// The process that holds the lock, or 0 if nobody does
pid_t recording_process(const std::string &path);

}  // namespace shot
