/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Puts together a script that a map file holds as numbered lines.

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace Script
{
	inline constexpr int MAX_MAP_LINES = 100000;
	inline constexpr int MAX_SCRIPT_SIZE = 1024 * 1024;

	// Line N of the text is the entry named N, whatever order the entries are in, so that an
	// error gives the number that the map shows. Returns false, with the reason, for an entry
	// that is not a line number.
	bool Join_Map_Lines(std::vector<std::pair<std::string, std::string>> const & entries, std::string & text, std::string & error);
}
