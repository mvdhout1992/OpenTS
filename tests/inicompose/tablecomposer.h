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
#include "ini.h"

#include <map>
#include <string>


// Finds files in a table, so that a test can lay out any set of them. Names match without
// regard to case, as they do on disk.
class TableComposerClass : public INIReferenceComposerClass
{
	public:
		TableComposerClass(void) {INIClass::Set_Composer(this);}
		~TableComposerClass(void) {INIClass::Set_Composer(NULL);}

		std::map<std::string, std::string> Files;

		// Other names for a file in the table.
		std::map<std::string, std::string> Aliases;

		int Reads = 0;

	protected:
		virtual ReadResult Read_Source(std::string const & name, std::size_t limit, SourceType & source) override;
		virtual std::string Identify(char const * name) override;
};


// Lists a section as "key=value" pairs separated by spaces.
std::string Section_Text(INIClass const & ini, char const * section);
