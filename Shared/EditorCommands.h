#pragma once

// The editor's text commands, such as: place pub 10 12 large staff=8

#include <ostream>
#include <string>

#include "Editor.h"

// Runs one command, printing any answer to out. Returns what went wrong, or an empty string.
std::string run_command(scenario_editor& editor, const std::string& command, std::ostream& out);

std::string command_help();

// The commands that would build this town from nothing. Unlike the binary file, they can be read and compared as text.
std::string write_script(const scenario& town);

// The town drawn in letters, north up, with square (0, 0) at the bottom left. A town wider than max_width characters is
// shrunk so that each letter covers several squares.
std::string draw_map(const scenario& town, area where, uint32_t max_width = 100);
std::string map_key();
