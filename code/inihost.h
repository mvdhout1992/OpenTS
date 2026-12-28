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

class FileClass;


/*
 * Saves a player's file that may name other files. The game works from a database holding the
 * values of all of them, and a save writes only the values that changed, only to the player's
 * file, and keeps the lines that name the others.
 */
class INIHostClass
{
	public:
		int Load(INIClass & values, FileClass & file);
		void Keep(INIClass const & values);
		int Save(INIClass const & values, FileClass & file);

		// Did the file loaded name other files, whether or not they could be used?
		bool Names_Files(void) const {return(IsNaming);}

	private:
		// The player's file on its own.
		INIClass Host;

		// The values that need no saving: those loaded, kept or already saved.
		INIClass Settled;

		// The file that overrides the player's, for each value one does override.
		INIClass Overrides;

		bool IsNaming = false;
};
