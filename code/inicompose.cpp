/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "inicompose.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <utility>


struct INIReferenceComposerClass::WalkType
{
	std::vector<INIPart> & Parts;
	std::string & Fault;

	int References = 0;
	std::size_t Bytes = 0;

	// The files being read, from the one asked for down to the current one.
	std::vector<std::string> Names;
	std::vector<std::string> Identities;
};


static bool Is_Device_Name(std::string_view component)
{
	std::string stem(component.substr(0, component.find('.')));
	while (!stem.empty() && stem.back() == ' ') stem.pop_back();
	std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) {return((char)std::toupper(c));});

	if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || stem == "CONIN$" || stem == "CONOUT$") {
		return(true);
	}
	return(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && std::isdigit((unsigned char)stem[3]) != 0);
}


/// <summary>
/// Checks that a reference names a file inside the folders the game searches. Folders may be
/// separated by either slash.
/// </summary>
/// <returns>The name with the system's own separators, or nothing for an absolute, drive or
/// network path, a path with a "." or ".." step, and a name Windows would alter or read as a
/// device.</returns>
std::optional<std::string> INIReferenceComposerClass::Contained_Name(std::string_view reference)
{
	if (reference.empty() || reference.size() >= _MAX_PATH) {
		return(std::nullopt);
	}

	std::string name;
	std::size_t start = 0;
	while (start <= reference.size()) {
		std::size_t const end = std::min(reference.find_first_of("\\/", start), reference.size());
		std::string_view const component = reference.substr(start, end - start);

		// Windows drops trailing dots and spaces, so this also refuses "." and "..".
		if (component.empty() || component.front() == ' ' || component.back() == '.' || component.back() == ' ') {
			return(std::nullopt);
		}
		if (std::any_of(component.begin(), component.end(), [](unsigned char c) {return(c < ' ' || std::string_view(":*?\"<>|").find((char)c) != std::string_view::npos);})) {
			return(std::nullopt);
		}
		if (Is_Device_Name(component)) {
			return(std::nullopt);
		}

		if (!name.empty()) {
			name += (char)std::filesystem::path::preferred_separator;
		}
		name += component;
		start = end + 1;
	}
	return(name);
}


bool INIReferenceComposerClass::Compose(std::string_view text, char const * name, std::vector<INIPart> & parts, std::string & fault)
{
	parts.clear();

	std::unique_ptr<INIClass> host = std::make_unique<INIClass>();
	host->Load_Alone(text, name);
	if (!host->Section_Present(INIClass::INHERIT_SECTION) && !host->Section_Present(INIClass::INCLUDE_SECTION)) {
		return(true);
	}

	WalkType walk{parts, fault};
	walk.Bytes = text.size();
	if (walk.Bytes > MAX_BYTES) {
		fault = std::string(name) + " and the files it refers to hold more than " + std::to_string(MAX_BYTES) + " bytes";
		return(false);
	}

	if (!Add_File(walk, std::move(host), name, Identify(name))) {
		parts.clear();
		return(false);
	}
	return(true);
}


bool INIReferenceComposerClass::Add_File(WalkType & walk, std::unique_ptr<INIClass> data, std::string const & name, std::string const & identity)
{
	INIClass const & file = *data;
	bool const ishost = walk.Names.empty();

	walk.Names.push_back(name);
	walk.Identities.push_back(identity);

	if (!Add_References(walk, file, INIClass::INHERIT_SECTION)) {
		return(false);
	}
	walk.Parts.push_back({name, std::move(data), ishost});
	if (!Add_References(walk, file, INIClass::INCLUDE_SECTION)) {
		return(false);
	}

	walk.Names.pop_back();
	walk.Identities.pop_back();
	return(true);
}


bool INIReferenceComposerClass::Add_References(WalkType & walk, INIClass const & data, char const * section)
{
	for (int index = 0; index < data.Entry_Count(section); index++) {
		std::string const reference = data.Get_String(section, data.Get_Entry(section, index));
		std::string const where = walk.Names.back() + " [" + section + "] names \"" + reference + "\"";

		std::optional<std::string> const name = Contained_Name(reference);
		if (!name.has_value()) {
			walk.Fault = where + ", which is not a plain name inside the game's folders";
			return(false);
		}
		if ((int)walk.Names.size() > MAX_LEVELS) {
			walk.Fault = where + ", which is more than " + std::to_string(MAX_LEVELS) + " files deep";
			return(false);
		}
		if (walk.References >= MAX_REFERENCES) {
			walk.Fault = where + ", which is one more than the " + std::to_string(MAX_REFERENCES) + " references allowed";
			return(false);
		}
		walk.References++;

		SourceType source;
		switch (Read_Source(*name, MAX_BYTES - walk.Bytes, source)) {
			case ReadResult::Read:
				break;

			case ReadResult::Missing:
				walk.Fault = where + ", which cannot be read";
				return(false);

			case ReadResult::TooLarge:
				walk.Fault = where + ", which takes the files past " + std::to_string(MAX_BYTES) + " bytes";
				return(false);
		}

		if (std::find(walk.Identities.begin(), walk.Identities.end(), source.Identity) != walk.Identities.end()) {
			walk.Fault = where + ", which is already being read";
			return(false);
		}
		walk.Bytes += source.Text.size();

		std::unique_ptr<INIClass> child = std::make_unique<INIClass>();
		child->Load_Alone(source.Text, name->c_str());
		if (!Add_File(walk, std::move(child), *name, source.Identity)) {
			return(false);
		}
	}
	return(true);
}
