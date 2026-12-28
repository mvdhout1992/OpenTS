/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ccinicomp.h"

#include "_mixfile.h"
#include "ccfile.h"
#include "mixfile.h"
#include "rawfile.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <windows.h>


static std::string Upper_Case(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {return((char)std::toupper(c));});
	return(text);
}


// The file classes look for a bare name in the user directory first, but not for a name with
// a folder in it.
static std::string Located_Name(std::string const & name)
{
	char const * user = CDFileClass::User_Path();
	if (user != NULL && !std::filesystem::path(name).is_absolute() && name.find((char)std::filesystem::path::preferred_separator) != std::string::npos) {
		std::string const owned = user + name;
		if (owned.size() < _MAX_PATH && RawFileClass(owned.c_str()).Is_Available()) {
			return(owned);
		}
	}
	return(name);
}


static std::string Identity_Of(char const * path)
{
	char text[64];

	// The volume and file number are the same for a short name, a link and a difference in case.
	HANDLE handle = CreateFile(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle != INVALID_HANDLE_VALUE) {
		BY_HANDLE_FILE_INFORMATION info;
		bool const known = GetFileInformationByHandle(handle, &info) != FALSE;
		CloseHandle(handle);
		if (known) {
			std::snprintf(text, sizeof(text), "disk:%08lX:%08lX%08lX", info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow);
			return(text);
		}
	}

	MFCD * mixfile = NULL;
	int offset = 0;
	if (MFCD::Offset(path, NULL, &mixfile, &offset, NULL) && mixfile != NULL) {
		std::snprintf(text, sizeof(text), ":%d", offset);
		return("mix:" + Upper_Case(mixfile->Filename) + text);
	}

	return("name:" + Upper_Case(path));
}


INIReferenceComposerClass::ReadResult CCINIComposerClass::Read_Source(std::string const & name, std::size_t limit, SourceType & source)
{
	CCFileClass file(Located_Name(name).c_str());
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return(ReadResult::Missing);
	}

	int const size = file.Size();
	if (size > 0 && (std::size_t)size > limit) {
		return(ReadResult::TooLarge);
	}

	source.Text = INIClass::Read_Text(file);
	file.Close();
	if ((int)source.Text.size() != size) {
		return(ReadResult::Missing);
	}

	source.Identity = Identity_Of(file.File_Name());
	return(ReadResult::Read);
}


std::string CCINIComposerClass::Identify(char const * name)
{
	return(Identity_Of(CCFileClass(name).File_Name()));
}
