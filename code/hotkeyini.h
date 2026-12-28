/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <vector>


// One line of the [Hotkey] section. Command is -1 for a name the game does not know.
struct HotkeyLine
{
	std::string Name;
	int Key = 0;
	int Command = -1;
};


// A key the game answers to, and the position of the command it runs.
struct HotkeyBinding
{
	int Key = 0;
	int Command = -1;
};


std::vector<HotkeyLine> Changed_Hotkey_Lines(std::vector<HotkeyLine> const & lines, std::vector<HotkeyBinding> const & before,
	std::vector<HotkeyBinding> const & after, std::vector<std::string> const & names);
