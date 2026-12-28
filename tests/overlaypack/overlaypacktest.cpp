/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the overlay sections of a map file in both entry sizes: what a write and a read keep,
// which entry marks an empty cell, and that cut or damaged data comes back short.

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "ini.h"
#include "lcw.h"
#include "overlaypack.h"
#include "xpipe.h"
#include "xstraw.h"

#include "doctest/doctest.h"

namespace {

int const CELLS = 512 * 512;
char const * const SECTION = "OverlayPack";


unsigned int Next_Random(unsigned int & seed)
{
	seed = seed * 1103515245u + 12345u;
	return(seed >> 8);
}


// Indices without a pattern pack to more than the 512,000 bytes the reader once stopped at.
std::vector<int> Random_Overlays(int highest)
{
	unsigned int seed = 7;
	std::vector<int> overlays(CELLS);
	for (int & overlay : overlays) {
		overlay = (int)(Next_Random(seed) % (unsigned)(highest + 2)) - 1;
	}
	return(overlays);
}


std::vector<unsigned char> Pack_Entries(std::vector<int> const & overlays, int entry_size)
{
	std::vector<unsigned char> data;
	for (int const overlay : overlays) {
		Append_Overlay_Entry(data, overlay, entry_size);
	}
	return(data);
}


// Writes the section, carries the INI through its text form, and reads the section back.
std::vector<unsigned char> Round_Trip(std::vector<unsigned char> const & data)
{
	INIClass written;
	Write_Overlay_Section(written, SECTION, data);

	std::string text(4 << 20, '\0');
	BufferPipe pipe(text.data(), (int)text.size());
	int const length = written.Save(pipe);

	INIClass loaded;
	BufferStraw straw(text.data(), length);
	loaded.Load(straw);
	return(Read_Overlay_Section(loaded, SECTION, (int)data.size()));
}


bool Same_Overlays(std::vector<unsigned char> const & data, std::vector<int> const & overlays, int entry_size)
{
	for (int cell = 0; cell < (int)overlays.size(); cell++) {
		if (Fetch_Overlay_Entry(data, cell, entry_size) != overlays[cell]) {
			return(false);
		}
	}
	return(true);
}


// Decodes from buffers of exactly the stated sizes, so that a debug heap sees any overrun.
bool Expand(std::vector<unsigned char> const & block, int size, std::vector<unsigned char> & out)
{
	std::unique_ptr<unsigned char[]> source(new unsigned char[block.size()]);
	std::memcpy(source.get(), block.data(), block.size());
	out.assign(size, 0xCD);
	return(LCW_Uncomp_Safe(source.get(), (int)block.size(), out.data(), size));
}


TEST_CASE("the format decides the entry size")
{
	CHECK(Overlay_Entry_Size(2) == 1);
	CHECK(Overlay_Entry_Size(4) == 1);
	CHECK(Overlay_Entry_Size(5) == 2);
	CHECK(Overlay_Entry_Size(6) == 2);
}


TEST_CASE("a map is written in the wide format only when an index needs it")
{
	CHECK(Overlay_INI_Format(-1) == 4);
	CHECK(Overlay_INI_Format(254) == 4);
	CHECK(Overlay_INI_Format(255) == 5);
	CHECK(Overlay_INI_Format(65534) == 5);
}


TEST_CASE("only the all ones entry is an empty cell")
{
	std::vector<unsigned char> const narrow = {0x00, 0xFE, 0xFF};
	CHECK(Fetch_Overlay_Entry(narrow, 0, 1) == 0);
	CHECK(Fetch_Overlay_Entry(narrow, 1, 1) == 254);
	CHECK(Fetch_Overlay_Entry(narrow, 2, 1) == -1);
	CHECK(Fetch_Overlay_Entry(narrow, 3, 1) == -1);

	std::vector<unsigned char> const wide = {0xFF, 0x00, 0x00, 0x01, 0xFE, 0xFF, 0xFF, 0xFF, 0x05};
	CHECK(Fetch_Overlay_Entry(wide, 0, 2) == 255);
	CHECK(Fetch_Overlay_Entry(wide, 1, 2) == 256);
	CHECK(Fetch_Overlay_Entry(wide, 2, 2) == 65534);
	CHECK(Fetch_Overlay_Entry(wide, 3, 2) == -1);
	CHECK_MESSAGE(Fetch_Overlay_Entry(wide, 4, 2) == -1, "half an entry is an empty cell");
}


TEST_CASE("a full map of two byte entries survives a write and a read")
{
	std::vector<int> const overlays = Random_Overlays(65534);
	std::vector<unsigned char> const data = Pack_Entries(overlays, 2);
	REQUIRE(data.size() == (std::size_t)CELLS * 2);

	std::vector<unsigned char> const read = Round_Trip(data);
	CHECK(read.size() == data.size());
	CHECK(Same_Overlays(read, overlays, 2));
}


TEST_CASE("a full map of one byte entries survives a write and a read")
{
	std::vector<int> const overlays = Random_Overlays(254);
	std::vector<unsigned char> const data = Pack_Entries(overlays, 1);

	std::vector<unsigned char> const read = Round_Trip(data);
	CHECK(read.size() == data.size());
	CHECK(Same_Overlays(read, overlays, 1));
}


TEST_CASE("one byte data is too short for a two byte map")
{
	std::vector<unsigned char> const data(CELLS, 0xFF);

	INIClass ini;
	Write_Overlay_Section(ini, SECTION, data);
	CHECK(Read_Overlay_Section(ini, SECTION, CELLS * 2).size() == (std::size_t)CELLS);
}


TEST_CASE("a missing or empty section reads as nothing")
{
	INIClass ini;
	CHECK(Read_Overlay_Section(ini, SECTION, CELLS).empty());

	ini.Put_String(SECTION, "1", "=");
	CHECK(Read_Overlay_Section(ini, SECTION, CELLS).empty());

	Write_Overlay_Section(ini, SECTION, std::vector<unsigned char>());
	CHECK(ini.Entry_Count(SECTION) == 0);
}


TEST_CASE("a section cut anywhere keeps only its whole blocks")
{
	std::vector<unsigned char> const data = Pack_Entries(Random_Overlays(300), 2);

	INIClass whole;
	Write_Overlay_Section(whole, SECTION, data);
	int const lines = whole.Entry_Count(SECTION);

	for (int kept : {1, 2, lines / 3, lines / 2, lines - 1}) {
		INIClass cut;
		for (int line = 0; line < kept; line++) {
			char value[INIClass::MAX_LINE_LENGTH];
			char const * entry = whole.Get_Entry(SECTION, line);
			whole.Get_String(SECTION, entry, "", value, sizeof(value));
			cut.Put_String(SECTION, entry, value);
		}

		std::vector<unsigned char> const read = Read_Overlay_Section(cut, SECTION, (int)data.size());
		CHECK(read.size() < data.size());
		CHECK(read.size() % 8192 == 0);
		CHECK(std::memcmp(read.data(), data.data(), read.size()) == 0);
	}
}


TEST_CASE("a damaged block ends the read before its bytes")
{
	std::vector<unsigned char> const good(8192, 0x11);
	std::vector<unsigned char> packed(LCW_Comp_Bound(8192));
	int const length = LCW_Comp(good.data(), packed.data(), 8192);

	auto append = [](std::vector<unsigned char> & stream, unsigned char const * block, int size) {
		stream.push_back((unsigned char)(size & 0xFF));
		stream.push_back((unsigned char)(size >> 8));
		stream.push_back(0x00);
		stream.push_back(0x20);
		stream.insert(stream.end(), block, block + size);
	};

	// The second block ends after one byte although its header states 8,192.
	unsigned char const early[] = {0x81, 0x22, 0x80};
	std::vector<unsigned char> stream;
	append(stream, packed.data(), length);
	append(stream, early, sizeof(early));
	append(stream, packed.data(), length);

	INIClass ini;
	ini.Put_UUBlock(SECTION, stream.data(), (int)stream.size());
	CHECK(Read_Overlay_Section(ini, SECTION, 8192 * 3) == good);
}


TEST_CASE("the safe decoder agrees with LCW_Uncomp on whole blocks")
{
	unsigned int seed = 3;
	for (int size : {1, 2, 63, 64, 65, 300, 4097, 8192}) {
		for (int spread : {1, 2, 5, 256}) {
			std::vector<unsigned char> data(size);
			for (unsigned char & value : data) {
				value = (unsigned char)(Next_Random(seed) % (unsigned)spread);
			}

			std::vector<unsigned char> block(LCW_Comp_Bound(size));
			block.resize(LCW_Comp(data.data(), block.data(), size));

			std::vector<unsigned char> out;
			CHECK(Expand(block, size, out));
			CHECK(out == data);
		}
	}

	// The relative form counts a long copy back from the current position.
	std::vector<unsigned char> const relative = {0x00, 0x82, 'a', 'b', 0xC1, 0x02, 0x00, 0x80};
	std::vector<unsigned char> out;
	CHECK(Expand(relative, 6, out));
	CHECK(std::string(out.begin(), out.end()) == "ababab");
}


TEST_CASE("the safe decoder rejects a block that leaves its buffers")
{
	std::vector<unsigned char> out;

	CHECK_FALSE(Expand({0x83, 'a'}, 3, out));					// literals past the source
	CHECK_FALSE(Expand({0x81, 'a'}, 3, out));					// no command left
	CHECK_FALSE(Expand({0x81, 'a', 0x80}, 3, out));				// ends early
	CHECK_FALSE(Expand({0x81, 'a', 0xFE, 0x05}, 3, out));		// run cut short
	CHECK_FALSE(Expand({0x81, 'a', 0xFF, 0x05, 0x00, 0x00}, 3, out));
	CHECK_FALSE(Expand({0x81, 'a', 0x00, 0x02}, 4, out));		// copy from before the start
	CHECK_FALSE(Expand({0x81, 'a', 0xC0, 0xFF, 0xFF}, 4, out));	// copy from past the output
	CHECK_FALSE(Expand({0x00, 0x81, 'a', 0xC0, 0xFF, 0xFF}, 4, out));

	CHECK_MESSAGE(Expand({0x81, 'a', 0xFE, 0xFF, 0xFF, 'b'}, 3, out), "output past the end is dropped");
	CHECK(std::string(out.begin(), out.end()) == "abb");

	unsigned int seed = 11;
	for (int round = 0; round < 20000; round++) {
		std::vector<unsigned char> block(1 + Next_Random(seed) % 24);
		for (unsigned char & value : block) {
			value = (unsigned char)Next_Random(seed);
		}
		Expand(block, 1 + (int)(Next_Random(seed) % 512), out);
	}
}

}	// namespace
