/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the hotkey lines written to a file that takes others from the files it names. Each case
// applies the lines the way a save does and binds the keys the way the game does.

#include "hotkeyini.h"

#include <algorithm>
#include <string>
#include <vector>

#include "doctest/doctest.h"

namespace {

std::vector<std::string> const Names = { "Stop", "Guard", "Diplomacy" };


std::vector<HotkeyBinding> Bound(std::vector<HotkeyLine> const & lines)
{
	std::vector<HotkeyBinding> bindings;
	for (HotkeyLine const & line : lines) {
		bool const taken = std::any_of(bindings.begin(), bindings.end(), [&](HotkeyBinding const & held) { return(held.Key == line.Key); });
		if (line.Command >= 0 && line.Key != 0 && !taken) {
			bindings.push_back({ line.Key, line.Command });
		}
	}
	return(bindings);
}


// A file written later replaces the line and moves it to the end.
std::vector<HotkeyLine> Applied(std::vector<HotkeyLine> lines, std::vector<HotkeyLine> const & changes)
{
	for (HotkeyLine const & change : changes) {
		std::erase_if(lines, [&](HotkeyLine const & line) { return(line.Name == change.Name); });
		lines.push_back(change);
	}
	return(lines);
}


std::string Listed(std::vector<HotkeyBinding> bindings)
{
	std::sort(bindings.begin(), bindings.end(), [](HotkeyBinding const & one, HotkeyBinding const & two) { return(one.Key < two.Key); });
	std::string text;
	for (HotkeyBinding const & binding : bindings) {
		text += std::to_string(binding.Key) + ":" + Names[binding.Command] + " ";
	}
	return(text);
}


std::vector<HotkeyLine> Check_Round_Trip(std::vector<HotkeyLine> const & lines, std::vector<HotkeyBinding> const & after)
{
	std::vector<HotkeyLine> const changes = Changed_Hotkey_Lines(lines, Bound(lines), after, Names);
	CHECK(Listed(Bound(Applied(lines, changes))) == Listed(after));
	return(changes);
}

}


TEST_CASE("unchanged bindings write nothing")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 71, 1 }, { "Unknown", 9, -1 } };
	CHECK(Check_Round_Trip(lines, { { 83, 0 }, { 71, 1 } }).empty());
}


TEST_CASE("a rebound command writes its own line")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 71, 1 } };
	std::vector<HotkeyLine> const changes = Check_Round_Trip(lines, { { 84, 0 }, { 71, 1 } });
	REQUIRE(changes.size() == 1);
	CHECK(changes[0].Name == "Stop");
	CHECK(changes[0].Key == 84);
}


TEST_CASE("an unbound command is written with no key")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 71, 1 } };
	std::vector<HotkeyLine> const changes = Check_Round_Trip(lines, { { 71, 1 } });
	REQUIRE(changes.size() == 1);
	CHECK(changes[0].Key == 0);
}


TEST_CASE("two commands can trade keys")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 71, 1 } };
	CHECK(Check_Round_Trip(lines, { { 71, 0 }, { 83, 1 } }).size() == 2);
}


TEST_CASE("a key taken from another command does not go back to it")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 71, 1 } };
	Check_Round_Trip(lines, { { 71, 0 } });
}


TEST_CASE("a line that had lost its key stays without it when the winner moves away")
{
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 }, { "Guard", 83, 1 } };
	Check_Round_Trip(lines, { { 84, 0 } });
}


TEST_CASE("a command under an older name does not keep its old key")
{
	std::vector<HotkeyLine> const lines = { { "ToggleRadar", 82, 2 }, { "Stop", 83, 0 } };
	std::vector<HotkeyLine> const changes = Check_Round_Trip(lines, { { 81, 2 }, { 83, 0 } });
	CHECK(changes.size() == 2);
}


TEST_CASE("a command holding two keys is written with the one the player added")
{
	std::vector<HotkeyBinding> const before = { { 83, 0 }, { 27, 0 } };
	std::vector<HotkeyLine> const lines = { { "Stop", 83, 0 } };
	std::vector<HotkeyLine> const changes = Changed_Hotkey_Lines(lines, before, { { 27, 0 }, { 65, 0 } }, Names);
	REQUIRE(changes.size() == 1);
	CHECK(changes[0].Key == 65);
}
