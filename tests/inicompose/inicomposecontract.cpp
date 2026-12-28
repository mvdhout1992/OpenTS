/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins how the [$Inherit] and [$Include] sections combine files: the order they merge in, what
// a load that cannot be completed leaves behind, the names and limits that are refused, and
// that a file without the sections loads as it did before they existed.

#include "tablecomposer.h"

#include "random.h"
#include "rndstraw.h"
#include "xstraw.h"

#include <algorithm>
#include <cctype>

#include "doctest/doctest.h"

// Only an encrypted mixfile draws on the random numbers, and this harness writes none.
Random3Class::Random3Class(unsigned, unsigned) : Seed(0), Index(0) {}
int Random3Class::operator() (void) { return(0); }
RandomStraw CryptRandom;

// Caching a mixfile calls back into the game loop, which this harness does not run.
void Call_Back(void)
{
}


std::string TableComposerClass::Identify(char const * name)
{
	std::string text(name);
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return(c == '/' ? '\\' : (char)std::toupper(c)); });

	auto const alias = Aliases.find(text);
	return(alias != Aliases.end() ? alias->second : text);
}


INIReferenceComposerClass::ReadResult TableComposerClass::Read_Source(std::string const & name, std::size_t limit, SourceType & source)
{
	Reads++;
	source.Identity = Identify(name.c_str());
	auto const found = Files.find(source.Identity);
	if (found == Files.end()) {
		return(ReadResult::Missing);
	}
	if (found->second.size() > limit) {
		return(ReadResult::TooLarge);
	}
	source.Text = found->second;
	return(ReadResult::Read);
}


std::string Section_Text(INIClass const & ini, char const * section)
{
	std::string text;
	for (int index = 0; index < ini.Entry_Count(section); index++) {
		char const * entry = ini.Get_Entry(section, index);
		text += (text.empty() ? "" : " ") + std::string(entry) + "=" + ini.Get_String(section, entry);
	}
	return(text);
}


TEST_CASE("inherited files give way to the file naming them and included files override it")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[A]\nBase=base\nHost=base\nOver=base\n";
	files.Files["OVER.INI"] = "[A]\nOver=over\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Include]\n1=over.ini\n[A]\nHost=host\nOver=host\n[$Inherit]\n1=base.ini\n", "HOST.INI"));

	CHECK(ini.Get_String("A", "Base") == "base");
	CHECK(ini.Get_String("A", "Host") == "host");
	CHECK(ini.Get_String("A", "Over") == "over");
	CHECK(ini.Is_Composed());
	CHECK(ini.Composition_Fault().empty());
	CHECK_MESSAGE(!ini.Section_Present("$Include"), "the sections naming files are not data");
	CHECK(!ini.Section_Present("$Inherit"));
}


TEST_CASE("the file listed later wins in either section, whatever its key")
{
	TableComposerClass files;
	files.Files["ONE.INI"] = "[A]\nX=one\n";
	files.Files["TWO.INI"] = "[A]\nX=two\n";

	INIClass inherited;
	CHECK(inherited.Load_Text("[$Inherit]\n9=one.ini\n1=two.ini\n", "HOST.INI"));
	CHECK(inherited.Get_String("A", "X") == "two");

	INIClass included;
	CHECK(included.Load_Text("[$Include]\n9=one.ini\n1=two.ini\n", "HOST.INI"));
	CHECK(included.Get_String("A", "X") == "two");
}


TEST_CASE("a file that is named composes with its own bases and overlays first")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[$Inherit]\n1=basebase.ini\n[$Include]\n1=baseover.ini\n[A]\nX=base\n[L]\nbase=1\n";
	files.Files["BASEBASE.INI"] = "[A]\nX=basebase\nY=basebase\n[L]\nbasebase=1\n";
	files.Files["BASEOVER.INI"] = "[A]\nX=baseover\nZ=baseover\n[L]\nbaseover=1\n";
	files.Files["OVER.INI"] = "[$Inherit]\n1=overbase.ini\n[A]\nZ=over\n[L]\nover=1\n";
	files.Files["OVERBASE.INI"] = "[A]\nY=overbase\nZ=overbase\n[L]\noverbase=1\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Inherit]\n1=base.ini\n[$Include]\n1=over.ini\n[A]\nW=host\n[L]\nhost=1\n", "HOST.INI"));

	CHECK(ini.Get_String("A", "X") == "baseover");
	CHECK_MESSAGE(ini.Get_String("A", "Y") == "overbase", "an overlay's base still overrides the host's base");
	CHECK(ini.Get_String("A", "Z") == "over");
	CHECK(Section_Text(ini, "L") == "basebase=1 base=1 baseover=1 host=1 overbase=1 over=1");
}


TEST_CASE("the result is the same as loading the files one after another")
{
	TableComposerClass files;
	std::string const base = "[Types]\n0=A\n1=B\n[A]\nCost=1\nName=Base\n";
	std::string const host = "[A]\nCost=2\n[Types]\n2=C\n0=D\n";
	std::string const over = "[B]\nCost=3\n[A]\nName=Over\n";
	files.Files["BASE.INI"] = base;
	files.Files["OVER.INI"] = over;

	INIClass composed;
	CHECK(composed.Load_Text(host + "[$Inherit]\n1=base.ini\n[$Include]\n1=over.ini\n", "HOST.INI"));

	INIClass stacked;
	stacked.Load_Alone(base, "BASE.INI");
	stacked.Load_Alone(host, "HOST.INI");
	stacked.Load_Alone(over, "OVER.INI");

	REQUIRE(composed.Section_Count() == stacked.Section_Count());
	for (char const * section : { "Types", "A", "B" }) {
		CHECK(Section_Text(composed, section) == Section_Text(stacked, section));
	}
	CHECK(Section_Text(composed, "Types") == "1=B 2=C 0=D");
}


TEST_CASE("a composed file merges where it is loaded, and later loads do not repeat its files")
{
	TableComposerClass files;
	files.Files["OVER.INI"] = "[A]\nX=over\n";

	INIClass ini;
	CHECK(ini.Load_Text("[A]\nX=first\nY=first\n", "RULES.INI"));
	CHECK(ini.Load_Text("[$Include]\n1=over.ini\n[A]\nY=second\n", "EXPANSION.INI"));
	CHECK(ini.Get_String("A", "X") == "over");
	CHECK(ini.Get_String("A", "Y") == "second");
	CHECK(files.Reads == 1);

	CHECK(ini.Load_Text("[A]\nX=map\n", "MAP.INI"));
	CHECK_MESSAGE(ini.Get_String("A", "X") == "map", "the expansion's overlay does not come back over the map");
	CHECK_FALSE(ini.Is_Composed());
	CHECK(files.Reads == 1);
}


TEST_CASE("a digest belongs to the file holding it")
{
	TableComposerClass files;
	files.Files["OVER.INI"] = "[Digest]\n1=over\n2=over\n[A]\nX=over\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Include]\n1=over.ini\n[Digest]\n1=host\n", "HOST.INI"));
	CHECK(Section_Text(ini, "Digest") == "1=host");
	CHECK(ini.Get_String("A", "X") == "over");
}


TEST_CASE("a file named twice loads twice")
{
	TableComposerClass files;
	files.Files["ONE.INI"] = "[$Inherit]\n1=shared.ini\n[A]\nX=one\n";
	files.Files["TWO.INI"] = "[$Inherit]\n1=shared.ini\n";
	files.Files["SHARED.INI"] = "[A]\nX=shared\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Include]\n1=one.ini\n2=two.ini\n", "HOST.INI"));
	CHECK_MESSAGE(ini.Get_String("A", "X") == "shared", "its second place in the order counts");
	CHECK(files.Reads == 4);
}


TEST_CASE("the sections naming files follow the ordinary rules for lines and repeats")
{
	TableComposerClass files;
	files.Files["ONE.INI"] = "[A]\nX=one\n";
	files.Files["TWO.INI"] = "[A]\nX=two\n";

	INIClass repeated;
	CHECK(repeated.Load_Text("[$Include]\n1=missing.ini\n1=one.ini ; comment\n", "HOST.INI"));
	CHECK_MESSAGE(repeated.Get_String("A", "X") == "one", "a repeated key keeps its later value");

	INIClass moved;
	CHECK(moved.Load_Text("[$Include]\n1=missing.ini\n2=one.ini\n[$Include]\n1=two.ini\n", "HOST.INI"));
	CHECK_MESSAGE(moved.Get_String("A", "X") == "two", "and moves to the end of its section");

	INIClass empty;
	CHECK(empty.Load_Text("[$Include]\n1=\nstray\n=one.ini\n[A]\nX=host\n", "HOST.INI"));
	CHECK(empty.Get_String("A", "X") == "host");
	CHECK_FALSE(empty.Is_Composed());

	INIClass lower;
	CHECK(lower.Load_Text("[$include]\n1=one.ini\n[A]\nX=host\n", "HOST.INI"));
	CHECK_MESSAGE(lower.Get_String("A", "X") == "host", "section names are matched exactly");

	INIClass commented;
	CHECK(commented.Load_Text("; [$Include]\n[A]\nX=host\n", "HOST.INI"));
	CHECK_FALSE(commented.Is_Composed());
}


TEST_CASE("a load that cannot use a file it names changes nothing")
{
	TableComposerClass files;
	files.Files["GOOD.INI"] = "[A]\nX=good\n[New]\nY=good\n";
	files.Files["DEEP.INI"] = "[$Inherit]\n1=missing.ini\n";

	INIClass ini;
	CHECK(ini.Load_Text("[A]\nX=before\n", "BEFORE.INI"));

	for (char const * name : { "missing.ini", "deep.ini", "..\\good.ini" }) {
		CHECK_FALSE(ini.Load_Text(std::string("[$Include]\n1=good.ini\n2=") + name + "\n[A]\nX=host\n", "HOST.INI"));
		CHECK_FALSE(ini.Composition_Fault().empty());
		CHECK(ini.Section_Count() == 1);
		CHECK(Section_Text(ini, "A") == "X=before");
	}

	CHECK(ini.Load_Text("[A]\nX=after\n", "AFTER.INI"));
	CHECK_MESSAGE(ini.Composition_Fault().empty(), "the next load starts clean");
}


TEST_CASE("a file that leads back to itself is refused under any of its names")
{
	TableComposerClass files;
	files.Files["SELF.INI"] = "[$Inherit]\n1=Self.ini\n";
	files.Files["ONE.INI"] = "[$Inherit]\n1=sub/two.ini\n";
	files.Files["SUB\\TWO.INI"] = "[$Include]\n1=alias.ini\n";
	files.Aliases["ALIAS.INI"] = "ONE.INI";

	INIClass ini;
	CHECK_FALSE(ini.Load_Text("[$Include]\n1=self.ini\n", "HOST.INI"));
	CHECK_FALSE(ini.Load_Text("[$Include]\n1=one.ini\n", "HOST.INI"));
	CHECK_FALSE(ini.Load_Text("[$Include]\n1=host.ini\n", "HOST.INI"));
	CHECK_FALSE(ini.Load_Text(files.Files["ONE.INI"], "One.ini"));
	CHECK(ini.Section_Count() == 0);
}


TEST_CASE("only names inside the searched folders are accepted")
{
	auto const contained = [](char const * name) { return(INIReferenceComposerClass::Contained_Name(name)); };

	CHECK(contained("rules.ini") == std::string("rules.ini"));
	CHECK(contained("mods/tanks.ini") == std::string("mods\\tanks.ini"));
	CHECK(contained("mods\\more tanks\\a..b.ini") == std::string("mods\\more tanks\\a..b.ini"));
	CHECK(contained("COMMON.INI").has_value());
	CHECK(contained("console.ini").has_value());

	for (char const * name : { "", "\\a.ini", "/a.ini", "C:\\a.ini", "C:a.ini", "\\\\server\\share\\a.ini", "//server/share/a.ini",
			"\\\\?\\C:\\a.ini", "..\\a.ini", "../a.ini", "mods/../../a.ini", "mods\\..\\a.ini", ".\\a.ini", "mods\\.\\a.ini", "...\\a.ini",
			".. \\a.ini", "mods\\\\a.ini", "mods\\", "a.ini:stream", "a.ini.", "a.ini ", " a.ini", "a?.ini", "*.ini", "a|b.ini", "a\tb.ini",
			"NUL", "nul.ini", "mods\\con.ini", "com1.ini", "LPT9", "CONIN$" }) {
		CHECK_MESSAGE(!contained(name).has_value(), name);
	}

	CHECK(contained(std::string(_MAX_PATH - 1, 'a').c_str()).has_value());
	CHECK_FALSE(contained(std::string(_MAX_PATH, 'a').c_str()).has_value());
}


TEST_CASE("files nest 32 levels deep and no deeper")
{
	TableComposerClass files;
	for (int level = 1; level <= 33; level++) {
		files.Files["L" + std::to_string(level) + ".INI"] = "[$Inherit]\n1=l" + std::to_string(level + 1) + ".ini\n";
	}
	files.Files["L32.INI"] = "[A]\nX=deepest\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Inherit]\n1=l1.ini\n", "HOST.INI"));
	CHECK(ini.Get_String("A", "X") == "deepest");

	files.Files["L32.INI"] = "[$Inherit]\n1=l33.ini\n";
	files.Files["L33.INI"] = "[A]\nX=too deep\n";
	INIClass deeper;
	CHECK_FALSE(deeper.Load_Text("[$Inherit]\n1=l1.ini\n", "HOST.INI"));
	CHECK(deeper.Section_Count() == 0);
}


TEST_CASE("one load brings in 256 files and no more, counting each time a file is named")
{
	TableComposerClass files;
	files.Files["ONE.INI"] = "[A]\nX=one\n";

	std::string host = "[$Include]\n";
	for (int index = 0; index < 256; index++) {
		host += std::to_string(index) + "=one.ini\n";
	}

	INIClass ini;
	CHECK(ini.Load_Text(host, "HOST.INI"));
	CHECK(files.Reads == 256);
	CHECK_MESSAGE(ini.Load_Text(host, "HOST.INI"), "each load has its own allowance");

	CHECK_FALSE(ini.Load_Text(host + "256=one.ini\n", "HOST.INI"));
}


TEST_CASE("one load reads 16 MiB and no more, counting the file asked for")
{
	std::size_t const limit = 16 * 1024 * 1024;
	std::string const host = "[$Include]\n1=big.ini\n2=small.ini\n";
	std::string const small = "[A]\nX=1\n";
	std::string const start = "[A]\nY=1\n;";

	TableComposerClass files;
	files.Files["SMALL.INI"] = small;
	files.Files["BIG.INI"] = start + std::string(limit - host.size() - small.size() - start.size(), 'x');

	INIClass ini;
	CHECK(ini.Load_Text(host, "HOST.INI"));
	CHECK(Section_Text(ini, "A") == "Y=1 X=1");

	files.Files["SMALL.INI"] = small + "\n";
	INIClass larger;
	CHECK_FALSE(larger.Load_Text(host, "HOST.INI"));
	CHECK(larger.Section_Count() == 0);

	INIClass alone;
	CHECK_MESSAGE(alone.Load_Text(start + std::string(limit, 'x'), "HOST.INI"), "a file that names no other has no limit");
}


TEST_CASE("text without a file name, and text loaded alone, brings in nothing")
{
	TableComposerClass files;
	files.Files["OVER.INI"] = "[A]\nX=over\n";
	std::string const text = "[$Include]\n1=over.ini\n[A]\nX=host\n";

	INIClass unnamed;
	CHECK(unnamed.Load_Text(text, NULL));
	CHECK(unnamed.Get_String("A", "X") == "host");
	CHECK(unnamed.Get_String("$Include", "1") == "over.ini");

	INIClass alone;
	CHECK(alone.Load_Alone(text, "HOST.INI"));
	CHECK(alone.Get_String("A", "X") == "host");

	INIClass fragment;
	BufferStraw straw(text.data(), (int)text.size());
	CHECK(fragment.Load(straw));
	CHECK(fragment.Get_String("A", "X") == "host");
	CHECK(files.Reads == 0);
}


TEST_CASE("the file overriding a value of the file asked for is named")
{
	TableComposerClass files;
	files.Files["BASE.INI"] = "[A]\nX=base\n";
	files.Files["OVER.INI"] = "[A]\nY=over\n";

	INIClass ini;
	CHECK(ini.Load_Text("[$Inherit]\n1=base.ini\n[$Include]\n1=over.ini\n[A]\nZ=host\n", "HOST.INI"));
	CHECK((ini.Overriding_File("A", "X") == NULL));
	CHECK((ini.Overriding_File("A", "Z") == NULL));
	CHECK((ini.Overriding_File("A", "None") == NULL));
	REQUIRE((ini.Overriding_File("A", "Y") != NULL));
	CHECK(std::string(ini.Overriding_File("A", "Y")) == "over.ini");
}
