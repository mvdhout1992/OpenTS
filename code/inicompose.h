/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "ini.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>


// One file of a composed load.
struct INIPart
{
	std::string Name;
	std::unique_ptr<INIClass> Data;

	// The file that was asked for, as opposed to one it refers to.
	bool IsHost = false;
};


// Finds the files that the [$Inherit] and [$Include] sections of an INI file name.
class INIComposerClass
{
	public:
		virtual ~INIComposerClass(void) = default;

		/*
		 * Lists the files that make up the named text, in the order they are merged, so that a
		 * later file overrides an earlier one. The list is empty when the text refers to no
		 * file. False means the text cannot be composed, and fault then says why.
		 */
		virtual bool Compose(std::string_view text, char const * name, std::vector<INIPart> & parts, std::string & fault) = 0;
};


// Follows the references of a file through a file system that a derived class supplies.
class INIReferenceComposerClass : public INIComposerClass
{
	public:
		// The limits on one composed load. The file asked for is at level zero; it counts
		// toward the bytes and not toward the files.
		static constexpr int MAX_LEVELS = 32;
		static constexpr int MAX_REFERENCES = 256;
		static constexpr std::size_t MAX_BYTES = 16 * 1024 * 1024;

		virtual bool Compose(std::string_view text, char const * name, std::vector<INIPart> & parts, std::string & fault) override;

		static std::optional<std::string> Contained_Name(std::string_view reference);

	protected:
		enum class ReadResult {
			Read,
			Missing,
			TooLarge,
		};

		struct SourceType {
			std::string Text;

			// The same for every name that reaches the same file.
			std::string Identity;
		};

		// Reads the file a contained name refers to, unless it holds more than limit bytes.
		virtual ReadResult Read_Source(std::string const & name, std::size_t limit, SourceType & source) = 0;

		// Identifies the file asked for in the way Read_Source identifies the files it reads.
		virtual std::string Identify(char const * name) = 0;

	private:
		struct WalkType;

		bool Add_File(WalkType & walk, std::unique_ptr<INIClass> data, std::string const & name, std::string const & identity);
		bool Add_References(WalkType & walk, INIClass const & data, char const * section);
};
