/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "hotkeyini.h"

#include <algorithm>
#include <cstddef>


static int Command_On(std::vector<HotkeyBinding> const & bindings, int key)
{
	auto found = std::find_if(bindings.begin(), bindings.end(), [key](HotkeyBinding const & binding) {return(binding.Key == key);});
	return(found != bindings.end() ? found->Command : -1);
}


static std::vector<int> Keys_Of(std::vector<HotkeyBinding> const & bindings, int command)
{
	std::vector<int> keys;
	for (HotkeyBinding const & binding : bindings) {
		if (binding.Command == command) {
			keys.push_back(binding.Key);
		}
	}
	std::sort(keys.begin(), keys.end());
	return(keys);
}


/// <summary>
/// Works out the [Hotkey] lines that turn one set of bindings into another, for a file that
/// takes other lines from the files it names. A line with a key of zero unbinds its command.
/// </summary>
/// <param name="lines">The lines in force, from every file, in the order they are read.</param>
/// <param name="before">The bindings the game had.</param>
/// <param name="after">The bindings the player chose.</param>
/// <param name="names">The name each command is written under, by position.</param>
/// <returns>The lines to write; none for a command whose keys and competing lines are
/// unaffected.</returns>
std::vector<HotkeyLine> Changed_Hotkey_Lines(std::vector<HotkeyLine> const & lines, std::vector<HotkeyBinding> const & before,
	std::vector<HotkeyBinding> const & after, std::vector<std::string> const & names)
{
	std::vector<HotkeyLine> changes;
	std::vector<bool> changed(names.size(), false);

	for (std::size_t index = 0; index < names.size(); index++) {
		int const command = (int)index;
		std::vector<int> const old = Keys_Of(before, command);
		std::vector<int> const now = Keys_Of(after, command);
		if (old == now) {
			continue;
		}
		changed[index] = true;

		// The file holds one key for each command, so a key the player just gave it goes first.
		int key = now.empty() ? 0 : now.back();
		for (int candidate : now) {
			if (std::find(old.begin(), old.end(), candidate) == old.end()) {
				key = candidate;
			}
		}

		bool const written = std::any_of(lines.begin(), lines.end(), [&](HotkeyLine const & line) {return(line.Name == names[index]);});
		if (key != 0 || written) {
			changes.push_back({names[index], key, command});
		}
	}

	for (HotkeyLine const & line : lines) {
		if (line.Command < 0 || line.Command >= (int)names.size() || line.Key == 0) {
			continue;
		}

		if (changed[line.Command]) {
			// An older name for the command would keep its old key bound.
			if (line.Name != names[line.Command]) {
				changes.push_back({line.Name, 0, line.Command});
			}
			continue;
		}

		// The first line for a key wins, so one that lost its key to another command would take
		// it back once that command gives it up.
		if (Command_On(before, line.Key) != Command_On(after, line.Key) && Command_On(after, line.Key) != line.Command) {
			changes.push_back({line.Name, 0, line.Command});
		}
	}
	return(changes);
}
