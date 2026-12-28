/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins what saving a player's file writes: every value when it names no other files, and only
// what changed when it does.

#include "tablecomposer.h"

#include "inihost.h"
#include "ramfile.h"

#include "doctest/doctest.h"

namespace {

// A file held in memory under a name, since a file without one never brings in others.
class NamedFileClass : public RAMFileClass
{
	public:
		NamedFileClass(void * buffer, int length) : RAMFileClass(buffer, length) {}
		virtual char const * File_Name(void) const override {return("SUN.INI");}
};


void Load(INIHostClass & host, INIClass & values, std::string text)
{
	NamedFileClass file(text.data(), (int)text.size());
	host.Load(values, file);
}


std::string Save(INIHostClass & host, INIClass const & values)
{
	std::string buffer(4096, '\0');
	NamedFileClass file(buffer.data(), (int)buffer.size());
	int const size = host.Save(values, file);
	return(buffer.substr(0, size));
}


// The [Options] section of a saved file.
std::string Options_In(std::string const & text)
{
	INIClass ini;
	ini.Load_Alone(text, "SUN.INI");
	return(Section_Text(ini, "Options"));
}

}


TEST_CASE("a file that names no others is written out in full")
{
	TableComposerClass files;
	INIClass values;
	INIHostClass host;
	Load(host, values, "[Options]\nA=1\n");
	CHECK_FALSE(host.Names_Files());

	values.Put_Int("Options", "B", 2);
	INIClass saved;
	saved.Load_Alone(Save(host, values), "SUN.INI");
	CHECK(Section_Text(saved, "Options") == "A=1 B=2");
}


TEST_CASE("a save adds only what changed and keeps the lines naming files")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[Options]\nBase=1\nChanged=1\n";
	files.Files["OVER.INI"] = "[Options]\nOver=1\n";

	INIClass values;
	INIHostClass host;
	Load(host, values, "[$Inherit]\nx=base.ini\n[$Include]\ny=over.ini\n[Options]\nOwn=1\n");
	CHECK(host.Names_Files());

	values.Put_Int("Options", "Base", 1);
	values.Put_Int("Options", "Changed", 2);
	values.Put_Int("Options", "Over", 2);
	INIClass saved;
	saved.Load_Alone(Save(host, values), "SUN.INI");
	CHECK(Section_Text(saved, "$Inherit") == "x=base.ini");
	CHECK(Section_Text(saved, "$Include") == "y=over.ini");
	CHECK(Section_Text(saved, "Options") == "Own=1 Changed=2 Over=2");
}


TEST_CASE("a value put back to what it was is saved again")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[Options]\nX=1\n";

	INIClass values;
	INIHostClass host;
	Load(host, values, "[$Inherit]\n1=base.ini\n");

	values.Put_Int("Options", "X", 2);
	CHECK(Options_In(Save(host, values)) == "X=2");
	values.Put_Int("Options", "X", 1);
	CHECK(Options_In(Save(host, values)) == "X=1");
}


TEST_CASE("a value the game spells differently, or fills in itself, is not a change")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[Options]\nToolTips=true\n";

	INIClass values;
	INIHostClass host;
	Load(host, values, "[$Inherit]\n1=base.ini\n[Options]\nSpeed=007\n");

	INIClass written;
	written.Put_Bool("Options", "ToolTips", true);
	written.Put_Int("Options", "Speed", 7);
	written.Put_Int("Options", "Default", 4);
	host.Keep(written);

	values.Put_Bool("Options", "ToolTips", true);
	values.Put_Int("Options", "Speed", 7);
	values.Put_Int("Options", "Default", 4);
	CHECK(Options_In(Save(host, values)) == "Speed=007");

	values.Put_Bool("Options", "ToolTips", false);
	CHECK(Options_In(Save(host, values)) == "Speed=007 ToolTips=no");
}


TEST_CASE("a value the game removes leaves the player's file")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[Options]\nBase=1\n";

	INIClass values;
	INIHostClass host;
	Load(host, values, "[$Inherit]\n1=base.ini\n[Options]\nOwn=1\nKept=1\n");

	values.Clear("Options", "Own");
	INIClass saved;
	saved.Load_Alone(Save(host, values), "SUN.INI");
	CHECK(Section_Text(saved, "Options") == "Kept=1");
	CHECK(Section_Text(saved, "$Inherit") == "1=base.ini");
}


TEST_CASE("a file whose references cannot be used loads and saves on its own")
{
	TableComposerClass files;
	INIClass values;
	INIHostClass host;
	Load(host, values, "[$Inherit]\n1=missing.ini\n[Options]\nOwn=1\n");
	CHECK(host.Names_Files());
	CHECK(values.Get_Int("Options", "Own", 0) == 1);

	values.Put_Int("Options", "Own", 2);
	INIClass saved;
	saved.Load_Alone(Save(host, values), "SUN.INI");
	CHECK(Section_Text(saved, "$Inherit") == "1=missing.ini");
	CHECK(Section_Text(saved, "Options") == "Own=2");
}
