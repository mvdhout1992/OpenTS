/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "inicompose.h"

#include <cstddef>
#include <string>


// Finds the files an INI file names where the game finds any other file: in the user
// directory, the game's folders and the loaded MIX archives.
class CCINIComposerClass : public INIReferenceComposerClass
{
	protected:
		virtual ReadResult Read_Source(std::string const & name, std::size_t limit, SourceType & source) override;
		virtual std::string Identify(char const * name) override;
};
