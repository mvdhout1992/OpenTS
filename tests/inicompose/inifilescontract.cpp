/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises how the game itself finds the files an INI file names: through the search folders,
// the user directory and the mounted mixfiles, with a file recognized under any of its names.
// Every file this uses is one the harness makes itself.

#include <windows.h>

#include "ccfile.h"
#include "ccinicomp.h"
#include "cdfile.h"
#include "crc.h"
#include "ini.h"
#include "inihost.h"
#include "mixfile.h"
#include "rawfile.h"

#include <cstring>
#include <filesystem>
#include <string>

#include "doctest/doctest.h"

namespace {

void Write_File(std::string const & path, std::string const & contents)
{
	RawFileClass file(path.c_str());
	file.Open(FileClass::WRITE);
	file.Write(contents.data(), (int)contents.size());
	file.Close();
}


std::string Read_File(std::string const & path)
{
	RawFileClass file(path.c_str());
	return(INIClass::Read_Text(file));
}


struct GameFolderFixture
{
	std::filesystem::path Original = std::filesystem::current_path();
	std::string Root;
	CCINIComposerClass Composer;

	GameFolderFixture(void)
	{
		std::filesystem::path const root = std::filesystem::temp_directory_path() / ("opents-inicompose-" + std::to_string(GetCurrentProcessId()));
		std::filesystem::remove_all(root);
		std::filesystem::create_directories(root / "game" / "mods");
		std::filesystem::create_directories(root / "extra" / "mods");
		std::filesystem::create_directories(root / "user" / "mods");
		std::filesystem::current_path(root / "game");
		Root = root.string() + "\\";
		CDFileClass::Add_Search_Drive((Root + "extra\\").c_str());
		INIClass::Set_Composer(&Composer);
	}

	~GameFolderFixture(void)
	{
		INIClass::Set_Composer(NULL);
		CDFileClass::Clear_Search_Drives();
		CDFileClass::Set_User_Path(NULL);
		std::filesystem::current_path(Original);
		std::error_code error;
		std::filesystem::remove_all(Root, error);
	}
};


std::string Loaded_Value(INIClass & ini, char const * filename)
{
	CCFileClass file(filename);
	ini.Load(file);
	return(ini.Get_String("A", "X"));
}

}


TEST_CASE_FIXTURE(GameFolderFixture, "named files are found where the game finds other files")
{
	Write_File("HOST.INI", "[$Include]\n1=near.ini\n2=mods/far.ini\n");
	Write_File("NEAR.INI", "[A]\nX=near\nY=near\n");
	Write_File(Root + "extra\\mods\\FAR.INI", "[A]\nX=far\n");

	INIClass ini;
	CHECK(Loaded_Value(ini, "HOST.INI") == "far");
	CHECK(ini.Get_String("A", "Y") == "near");

	CDFileClass::Set_User_Path((Root + "user\\").c_str());
	Write_File(Root + "user\\mods\\FAR.INI", "[A]\nX=user\n");
	Write_File(Root + "user\\NEAR.INI", "[A]\nY=user\n");
	INIClass owned;
	CHECK_MESSAGE(Loaded_Value(owned, "HOST.INI") == "user", "the player's own copy comes first, in a folder too");
	CHECK(owned.Get_String("A", "Y") == "user");
}


TEST_CASE_FIXTURE(GameFolderFixture, "a named file can be inside a mixfile")
{
	std::string const contents = "[A]\nX=packed\n";
	MixFileClass::SubBlock block;
	block.CRC = CRCEngine()("PACKED.INI", 10);
	block.Offset = 0;
	block.Size = (int)contents.size();
	short const count = 1;
	int const size = block.Size;
	std::string archive;
	archive.append((char const *)&count, sizeof(count));
	archive.append((char const *)&size, sizeof(size));
	archive.append((char const *)&block, sizeof(block));
	Write_File("TEST.MIX", archive + contents);
	Write_File("HOST.INI", "[$Include]\n1=packed.ini\n");

	{
		MixFileClass mixfile("TEST.MIX", NULL);
		REQUIRE(mixfile.Is_Valid());
		INIClass ini;
		CHECK(Loaded_Value(ini, "HOST.INI") == "packed");
	}

	INIClass unmounted;
	CHECK(Loaded_Value(unmounted, "HOST.INI").empty());
	CHECK_FALSE(unmounted.Composition_Fault().empty());
}


TEST_CASE_FIXTURE(GameFolderFixture, "a file that names itself by another route is recognized")
{
	Write_File("HOST.INI", "[$Include]\n1=mods\\link.ini\n[A]\nX=host\n");
	REQUIRE(CreateHardLink("mods\\LINK.INI", "HOST.INI", NULL));

	INIClass ini;
	CHECK(Loaded_Value(ini, "HOST.INI").empty());
	CHECK(ini.Composition_Fault().find("already being read") != std::string::npos);
}


TEST_CASE_FIXTURE(GameFolderFixture, "saving a player's file leaves the files it names alone")
{
	std::string const base = "[Options]\nGameSpeed=3\nToolTips=yes\n";
	Write_File("SUN.INI", "[$Inherit]\n1=mods/base.ini\n[Options]\nScrollRate=2\n");
	Write_File("mods\\BASE.INI", base);

	INIClass values;
	INIHostClass host;
	CCFileClass file("SUN.INI");
	CHECK(host.Load(values, file));
	CHECK(values.Get_Int("Options", "GameSpeed", 0) == 3);

	values.Put_Int("Options", "GameSpeed", 5);
	CCFileClass out("SUN.INI");
	CHECK(host.Save(values, out) > 0);

	CHECK(Read_File("mods\\BASE.INI") == base);
	INIClass saved;
	saved.Load_Alone(Read_File("SUN.INI"), "SUN.INI");
	CHECK(saved.Get_String("$Inherit", "1") == "mods/base.ini");
	CHECK(saved.Get_Int("Options", "GameSpeed", 0) == 5);
	CHECK(saved.Get_Int("Options", "ScrollRate", 0) == 2);
	CHECK_FALSE(saved.Is_Present("Options", "ToolTips"));
}
