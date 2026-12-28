/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <vector>

class INIClass;


// The [Basic] NewINIFormat from which [OverlayPack] stores two bytes for each cell.
constexpr int WIDE_OVERLAY_INI_FORMAT = 5;


constexpr int Overlay_Entry_Size(int format)
{
	return(format >= WIDE_OVERLAY_INI_FORMAT ? 2 : 1);
}


// An entry with every bit set is an empty cell, so index 255 already needs two bytes.
constexpr int Overlay_INI_Format(int highest_index)
{
	return(highest_index >= 0xFF ? WIDE_OVERLAY_INI_FORMAT : 4);
}


int Fetch_Overlay_Entry(std::vector<unsigned char> const & entries, int index, int entry_size);
void Append_Overlay_Entry(std::vector<unsigned char> & entries, int overlay, int entry_size);

std::vector<unsigned char> Read_Overlay_Section(INIClass const & ini, char const * section, int size);
void Write_Overlay_Section(INIClass & ini, char const * section, std::vector<unsigned char> const & data);
