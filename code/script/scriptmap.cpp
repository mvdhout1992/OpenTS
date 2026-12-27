/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "script/scriptmap.h"

#include <charconv>
#include <map>

namespace Script
{

bool Join_Map_Lines(std::vector<std::pair<std::string, std::string>> const & entries, std::string & text, std::string & error)
{
	std::map<int, std::string const *> lines;
	for (auto const & [name, line] : entries) {
		int number = 0;
		auto const [end, result] = std::from_chars(name.data(), name.data() + name.size(), number);
		if (result != std::errc() || end != name.data() + name.size() || number < 1 || number > MAX_MAP_LINES) {
			error = "\"" + name + "\" is not a line number from 1 to " + std::to_string(MAX_MAP_LINES);
			return(false);
		}
		if (!lines.emplace(number, &line).second) {
			error = "line " + std::to_string(number) + " is there twice";
			return(false);
		}
	}

	text.clear();
	int next = 1;
	for (auto const & [number, line] : lines) {
		text.append(std::size_t(number - next), '\n');
		text += *line;
		text += '\n';
		next = number + 1;
		if (text.size() > std::size_t(MAX_SCRIPT_SIZE)) {
			error = "the script is larger than 1 MB";
			return(false);
		}
	}
	return(true);
}

}
