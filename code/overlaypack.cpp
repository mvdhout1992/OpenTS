/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "overlaypack.h"

#include "ini.h"
#include "lcw.h"
#include "lcwpipe.h"
#include "lcwstraw.h"
#include "xpipe.h"
#include "xstraw.h"

#include <cstddef>


/// <summary>
/// Fetches the overlay index stored at a position in unpacked [OverlayPack] data.
/// </summary>
/// <param name="index">The position, counted in entries.</param>
/// <param name="entry_size">The bytes in each entry, one or two.</param>
/// <returns>Returns with the overlay index, or -1 when the entry marks an empty cell or lies
/// past the end of the data.</returns>
int Fetch_Overlay_Entry(std::vector<unsigned char> const & entries, int index, int entry_size)
{
	std::size_t const offset = (std::size_t)index * entry_size;
	if (offset + entry_size > entries.size()) {
		return(-1);
	}

	if (entry_size == 1) {
		return(entries[offset] == 0xFF ? -1 : entries[offset]);
	}

	int const overlay = entries[offset] | (entries[offset + 1] << 8);
	return(overlay == 0xFFFF ? -1 : overlay);
}


/// <summary>
/// Adds a cell's overlay index to the end of unpacked [OverlayPack] data.
/// </summary>
/// <param name="overlay">The overlay index, or -1 for an empty cell. It must fit the entry
/// size; Overlay_INI_Format gives a format whose entries hold it.</param>
/// <param name="entry_size">The bytes in each entry, one or two.</param>
void Append_Overlay_Entry(std::vector<unsigned char> & entries, int overlay, int entry_size)
{
	entries.push_back((unsigned char)(overlay & 0xFF));
	if (entry_size > 1) {
		entries.push_back((unsigned char)((overlay >> 8) & 0xFF));
	}
}


/// <summary>
/// Reads and unpacks an overlay section.
/// </summary>
/// <param name="size">The number of unpacked bytes wanted. Any data after them is ignored.</param>
/// <returns>Returns with the unpacked bytes. There are fewer than size when the section is
/// missing, ends early, or holds a damaged block, whose bytes and all later ones are left
/// out.</returns>
std::vector<unsigned char> Read_Overlay_Section(INIClass const & ini, char const * section, int size)
{
	std::vector<unsigned char> data;

	int const lines = ini.Entry_Count(section);
	if (lines <= 0 || size <= 0) {
		return(data);
	}

	// Get_UUBlock reads at most 127 characters from a line, and they decode to fewer bytes.
	std::vector<unsigned char> packed((std::size_t)lines * 128);
	int const length = ini.Get_UUBlock(section, packed.data(), (int)packed.size());
	if (length <= 0) {
		return(data);
	}

	BufferStraw source(packed.data(), length);
	LCWStraw uncomp(LCWStraw::DECOMPRESS);
	uncomp.Get_From(&source);

	data.resize(size);
	data.resize(uncomp.Get(data.data(), size));
	return(data);
}


/// <summary>
/// Packs data into an overlay section, replacing what the section held.
/// </summary>
void Write_Overlay_Section(INIClass & ini, char const * section, std::vector<unsigned char> const & data)
{
	ini.Clear(section);
	if (data.empty()) {
		return;
	}

	int const block_size = 8 * 1024;
	std::size_t const blocks = (data.size() + block_size - 1) / block_size;
	std::vector<unsigned char> packed(blocks * (LCW_Comp_Bound(block_size) + 2 * sizeof(unsigned short)));

	BufferPipe sink(packed.data(), (int)packed.size());
	LCWPipe comp(LCWPipe::COMPRESS, block_size);
	comp.Put_To(&sink);

	int length = comp.Put(data.data(), (int)data.size());
	length += comp.Flush();
	ini.Put_UUBlock(section, packed.data(), length);
}
