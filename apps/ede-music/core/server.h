// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The user's own music server, for a system where none is running: its configuration and state
// live in one folder of the user, and it is started without a shell.
#ifndef EDE_MUSIC_SERVER_H
#define EDE_MUSIC_SERVER_H

#include <string>

namespace music {

std::string data_dir();     // $XDG_DATA_HOME/ede/music
std::string socket_path();  // of the own server
// The music folder of the user: XDG_MUSIC_DIR of user-dirs.dirs, else ~/Music
std::string default_music_folder();
// Writes the configuration of the own server for a music folder. False with error set.
bool write_config(const std::string &folder, std::string &error);
// Starts the own server (it goes to the background by itself). False with error set.
bool start_server(const std::string &folder, std::string &error);
bool stop_server(std::string &error);

}  // namespace music

#endif
