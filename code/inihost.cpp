/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "inihost.h"

#include "dbgprint.h"
#include "wwfile.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>


/// <summary>
/// Loads a player's file, with the files it names, into an empty database. When one of those
/// files cannot be used, the player's file is loaded without them.
/// </summary>
/// <returns>bool; Was a section header found?</returns>
int INIHostClass::Load(INIClass & values, FileClass & file)
{
	Host.Clear();
	Settled.Clear();
	Overrides.Clear();

	std::string const text = INIClass::Read_Text(file);
	std::string const name = file.File_Name() != NULL ? file.File_Name() : "";

	int result = values.Load_Text(text, name.c_str());
	bool const failed = !values.Composition_Fault().empty();
	IsNaming = failed || values.Is_Composed();
	if (!IsNaming) {
		return(result);
	}

	if (failed) {
		DebugString("INI: using the settings in %s without the files it names.\n", name.c_str());
		result = values.Load_Alone(text, name.c_str());
	}

	Host.Load_Alone(text, name.c_str());
	for (std::unique_ptr<INIClass::INISection> const & section : values.SectionList) {
		for (std::unique_ptr<INIClass::INIEntry> const & entry : section->EntryList) {
			Settled.Put_String(section->Section.c_str(), entry->Entry.c_str(), entry->Value.c_str());
			char const * source = values.Overriding_File(section->Section.c_str(), entry->Entry.c_str());
			if (source != NULL) {
				Overrides.Put_String(section->Section.c_str(), entry->Entry.c_str(), source);
			}
		}
	}
	return(result);
}


/// <summary>
/// Marks values as the ones in effect rather than changes the player made, so that a save
/// leaves each of them out until it differs. Pass them as the game would write them, because
/// that can differ from how the file spells the same value.
/// </summary>
void INIHostClass::Keep(INIClass const & values)
{
	if (!IsNaming) {
		return;
	}
	for (std::unique_ptr<INIClass::INISection> const & section : values.SectionList) {
		for (std::unique_ptr<INIClass::INIEntry> const & entry : section->EntryList) {
			Settled.Put_String(section->Section.c_str(), entry->Entry.c_str(), entry->Value.c_str());
		}
	}
}


/// <summary>
/// Saves the player's file. A file that names no others is replaced with every value given.
/// Otherwise the file keeps its own lines and gains the values that changed. A changed value
/// that one of the included files overrides is saved, and logged as having no effect.
/// </summary>
/// <returns>The number of bytes written.</returns>
int INIHostClass::Save(INIClass const & values, FileClass & file)
{
	if (!IsNaming) {
		return(values.Save(file));
	}

	for (std::unique_ptr<INIClass::INISection> const & section : values.SectionList) {
		char const * const name = section->Section.c_str();

		for (std::unique_ptr<INIClass::INIEntry> const & entry : section->EntryList) {
			char const * const key = entry->Entry.c_str();
			INIClass::INIEntry const * settled = Settled.Find_Entry(name, key);
			if (settled != NULL && settled->Value == entry->Value) {
				continue;
			}

			Host.Put_String(name, key, entry->Value.c_str());
			Settled.Put_String(name, key, entry->Value.c_str());
			if (Overrides.Is_Present(name, key)) {
				DebugString("INI: [%s] %s was saved to %s, but %s overrides it the next time the file is read.\n",
					name, key, file.File_Name(), Overrides.Get_String(name, key).c_str());
			}
		}
	}

	// A value the game removed goes from the player's file, where it can only have come from there.
	std::vector<std::pair<std::string, std::string>> removed;
	for (std::unique_ptr<INIClass::INISection> const & section : Settled.SectionList) {
		for (std::unique_ptr<INIClass::INIEntry> const & entry : section->EntryList) {
			if (Host.Is_Present(section->Section.c_str(), entry->Entry.c_str()) && !values.Is_Present(section->Section.c_str(), entry->Entry.c_str())) {
				removed.emplace_back(section->Section, entry->Entry);
			}
		}
	}
	for (auto const & [section, entry] : removed) {
		Host.Clear(section.c_str(), entry.c_str());
		Settled.Clear(section.c_str(), entry.c_str());
	}

	return(Host.Save(file));
}
