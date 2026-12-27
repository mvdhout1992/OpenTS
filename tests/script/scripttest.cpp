/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


// Tests the script runtime against a stand-in for the game: which functions scripts get, the
// limits, handler order, damage changes, saved data, and that one scripted match gives the
// same checksums in every build.
//
// Needs no game data.

#include "script/scriptbind.h"
#include "script/scriptmap.h"
#include "script/scriptruntime.h"

#include "doctest/doctest.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Script;


namespace {

struct FakeObject
{
	std::string Type;
	int House = 0;
	CellType Cell;
	int Health = 100;
};


class FakeHost : public HostClass
{
	public:
		int Frame(void) const override {return(FrameNumber);}

		int Random(int low, int high) override
		{
			Seed = Seed * 1103515245u + 12345u;
			return(low + int((Seed >> 16) % unsigned(high - low + 1)));
		}

		void Log(std::string const & text) override {Lines.push_back(text);}

		bool Is_Object(int id) const override {return(Objects.contains(id));}
		std::string Object_Type(int id) const override {return(Objects.at(id).Type);}
		int Object_House(int id) const override {return(Objects.at(id).House);}
		CellType Object_Cell(int id) const override {return(Objects.at(id).Cell);}
		int Object_Health(int id) const override {return(Objects.at(id).Health);}
		void Set_Object_Health(int id, int health) override {Objects.at(id).Health = health;}

		// Like the engine, this asks for before_damage while the calling script is running.
		void Destroy_Object(int id) override {Damage(id, 0, Objects.at(id).Health);}

		bool Order_Object(int, std::string const & mission, TargetType const & target) override
		{
			Lines.push_back("order " + mission + " " + std::to_string(target.index()));
			return(mission == "attack");
		}

		int Spawn(std::string const & type, int house, CellType cell) override
		{
			if (cell.X < 0) {
				return(0);
			}
			int const id = NextID++;
			Objects[id] = FakeObject{type, house, cell, 100};
			if (Runtime != nullptr) {
				EventType event;
				event.Kind = EventKind::CREATED;
				event.Fields.emplace_back("object", ObjectType{id});
				event.Fields.emplace_back("house", HouseType{house});
				Runtime->Queue(event);
			}
			return(id);
		}

		std::vector<int> Objects_Near(CellType cell, int radius) const override
		{
			std::vector<int> found;
			for (auto const & [id, object] : Objects) {
				if (std::abs(object.Cell.X - cell.X) <= radius && std::abs(object.Cell.Y - cell.Y) <= radius) {
					found.insert(found.begin(), id);
				}
			}
			return(found);
		}

		std::vector<UnitType> Units(void) const override
		{
			std::vector<UnitType> units;
			for (auto const & [id, object] : Objects) {
				units.push_back({id, object.House, object.Cell});
			}
			return(units);
		}

		std::vector<int> Houses(void) const override {return {1, 0};}
		int House_Credits(int id) const override {return(Credits.at(id));}
		void Add_House_Credits(int id, int amount) override {Credits.at(id) += amount;}
		bool Is_House_Human(int id) const override {return(Humans.contains(id));}
		bool Is_House_Defeated(int id) const override {return(Defeated.contains(id));}
		bool Is_House_Low_Power(int id) const override {return(LowPower.contains(id));}
		void Message_House(int id, std::string const & text) override {Lines.push_back("to " + std::to_string(id) + ": " + text);}

		// Stands in for the engine's own script functions.
		void Add_Types(lua_State * lua) override
		{
			luaL_Reg const object[] = {{"kind", [](lua_State * state) {lua_pushliteral(state, "vehicle"); return(1);}}, {nullptr, nullptr}};
			Add_Methods(lua, OBJECT_TYPE, object);
			luaL_Reg const cell[] = {{"sum", [](lua_State * state) {
				CellType const value = Check_Cell(state, 1);
				lua_pushinteger(state, value.X + value.Y);
				return(1);
			}}, {nullptr, nullptr}};
			Add_Methods(lua, CELL_TYPE, cell);
			luaL_Reg const methods[] = {{"twice", [](lua_State * state) {lua_pushinteger(state, Handle_ID(state, 1, "type") * 2); return(1);}}, {nullptr, nullptr}};
			luaL_Reg const fields[] = {{"cost", [](lua_State * state) {lua_pushinteger(state, Handle_ID(state, 1, "type") * 100); return(1);}}, {nullptr, nullptr}};
			Create_Handle_Type(lua, "type", methods, fields);
		}

		void Add_Functions(lua_State * lua) override
		{
			lua_newtable(lua);
			lua_pushcfunction(lua, [](lua_State * state) {Push_Handle(state, "type", Check_Int(state, 1)); return(1);});
			lua_setfield(lua, -2, "type");
			lua_pushcfunction(lua, [](lua_State * state) {Check_Running(state); return(0);});
			lua_setfield(lua, -2, "live");
			lua_pushcfunction(lua, [](lua_State * state) {Push_Ini_Value(state, luaL_checkstring(state, 1)); return(1);});
			lua_setfield(lua, -2, "value");
			lua_setfield(lua, -2, "rules");
		}

		void Damage(int id, int source, int amount)
		{
			FakeObject & object = Objects.at(id);
			amount = Runtime->Before_Damage(id, source, amount, "HE");
			if (amount <= 0) {
				return;
			}
			object.Health -= amount;
			if (object.Health > 0) {
				EventType event;
				event.Kind = EventKind::DAMAGED;
				event.Fields.emplace_back("target", ObjectType{id});
				event.Fields.emplace_back("amount", std::int64_t(amount));
				Runtime->Queue(event);
				return;
			}
			EventType event;
			event.Kind = EventKind::DESTROYED;
			event.Fields.emplace_back("object_id", std::int64_t(id));
			event.Fields.emplace_back("type", object.Type);
			event.Fields.emplace_back("house", HouseType{object.House});
			event.Fields.emplace_back("cell", object.Cell);
			event.Fields.emplace_back("cost", std::int64_t(805));
			if (source != 0) {
				event.Fields.emplace_back("killer_house", HouseType{Objects.at(source).House});
			}
			Objects.erase(id);
			Runtime->Queue(event);
		}

		bool Has_Line(std::string const & part) const
		{
			return(std::any_of(Lines.begin(), Lines.end(), [&](std::string const & line) {
				return(line.find(part) != std::string::npos);
			}));
		}

		RuntimeClass * Runtime = nullptr;
		int FrameNumber = 0;
		unsigned Seed = 1;
		int NextID = 1000001;
		std::map<int, FakeObject> Objects;
		std::map<int, int> Credits = {{0, 1000}, {1, 1000}};
		std::set<int> Humans = {0};
		std::set<int> Defeated;
		std::set<int> LowPower;
		std::vector<std::string> Lines;
};


struct MatchType
{
	explicit MatchType(std::vector<SourceType> sources, LimitsType const & limits = LimitsType()) :
		Sources(std::move(sources)),
		Runtime(std::make_unique<RuntimeClass>(Host, limits))
	{
		Host.Runtime = Runtime.get();
		IsLoaded = Runtime->Load(Sources, Error);
	}

	void Start(void)
	{
		REQUIRE_MESSAGE(IsLoaded, Error);
		EventType event;
		event.Kind = EventKind::MATCH_START;
		Runtime->Queue(event);
		Frame();
	}

	void Frame(void)
	{
		Runtime->Run_Frame();
		Host.FrameNumber++;
	}

	std::vector<SourceType> Sources;
	FakeHost Host;
	std::unique_ptr<RuntimeClass> Runtime;
	std::string Error;
	bool IsLoaded = false;
};


// Runs the text in match_start and returns the first line it prints, or the error.
std::string Run(std::string const & text, LimitsType const & limits = LimitsType())
{
	MatchType match({{"t.lua", "on('match_start', function() " + text + " end)"}}, limits);
	if (!match.IsLoaded) {
		return("load: " + match.Error);
	}
	match.Start();
	if (match.Host.Lines.empty()) {
		return("");
	}
	std::string const line = match.Host.Lines.front();
	return(line.starts_with("t.lua: ") ? line.substr(7) : line);
}


bool Contains(std::string const & text, std::string const & part)
{
	return(text.find(part) != std::string::npos);
}


void Trigger(MatchType & match, int number)
{
	EventType event;
	event.Kind = EventKind::TRIGGER;
	event.Fields.emplace_back("number", std::int64_t(number));
	match.Runtime->Queue(event);
}


// The example that the documentation shows, so that it cannot stop working unnoticed.
std::string Example(char const * name)
{
	std::ifstream file(std::string(OPENTS_SOURCE_DIR) + "/docs/mod-scripts/" + name, std::ios::binary);
	return(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
}


// Uses every kind of thing a script can do, with enough randomness and table work that a
// difference between two builds would show up.
char const * const BUSY = R"(
on("match_start", function()
  state.names = {}
  state.log = {}
  for _, house in ipairs(game.houses()) do
    for i = 1, 6 do
      world.spawn(i % 2 == 0 and "TITAN" or "CYBORG", { house = house, cell = { x = i, y = house.id * 3 } })
    end
  end
  after(1, "tick", { round = 1 })
end)

timer("tick", function(data)
  local words = {}
  for i = 1, 40 do words["k" .. random(1, 500)] = i end
  local text = ""
  for key, value in pairs(words) do text = text .. key .. value end
  state.names[data.round % 7] = text:sub(1, 60):upper()
  local near = world.objects_near({ x = random(1, 6), y = 1 }, 4, { type = "TITAN" })
  table.sort(near, function(a, b)
    if a:health() ~= b:health() then return a:health() < b:health() end
    return a.id < b.id
  end)
  if near[1] then near[1]:set_health(near[1]:health() // 2 + random(1, 40)) end
  if data.round % 25 == 0 and near[2] then near[2]:destroy() end
  local curve = math.floor((data.round ^ 1.37) * 1000 % 997)
  table.insert(state.log, curve)
  if #state.log > 20 then table.remove(state.log, 1) end
  after(random(1, 3), "tick", { round = data.round + 1 })
end)

on("destroyed", function(e)
  state.lost = (state.lost or 0) + (e.data.born or 1)
  world.spawn(e.type, { house = e.house, cell = { x = random(1, 6), y = e.cell.y } })
end)

on("before_damage", function(e)
  if e.target:type() == "TITAN" then e:percent(-random(0, 20)) end
end)

on("created", function(e)
  state["made" .. e.house.id] = (state["made" .. e.house.id] or 0) + 1
  e.object.data.born = random(1, 9)
  e.house.data.last = e.object.id
end)
)";


std::uint64_t Play(MatchType & match, int frames)
{
	HashClass hash;
	for (int count = 0; count < frames; count++) {
		if (match.Host.FrameNumber % 11 == 0 && !match.Host.Objects.empty()) {
			match.Host.Damage(match.Host.Objects.begin()->first, match.Host.Objects.rbegin()->first, 15);
		}
		match.Runtime->Run_Frame();
		hash.Add(std::int64_t(match.Runtime->Checksum(match.Host.FrameNumber)));
		match.Host.FrameNumber++;
	}
	return(hash.Value());
}

}


TEST_CASE("the example mod pays and doubles bounties")
{
	MatchType match({{"bounty.lua", Example("bounty.lua")}});
	match.Start();
	auto const kill = [&](void) {
		int const target = match.Host.Spawn("TITAN", 1, {1, 1});
		int const source = match.Host.Spawn("TITAN", 0, {2, 2});
		match.Host.Damage(target, source, 100);
		match.Frame();
	};
	kill();
	CHECK(match.Host.Credits[0] == 1080);

	EventType event;
	event.Kind = EventKind::CAPTURED;
	event.Fields.emplace_back("new_house", HouseType{0});
	match.Runtime->Queue(event);
	match.Frame();
	kill();
	CHECK(match.Host.Credits[0] == 1240);

	match.Host.FrameNumber += 900;
	match.Frame();
	kill();
	CHECK(match.Host.Credits[0] == 1320);
	CHECK(match.Host.Lines.empty());
}


TEST_CASE("the examples for the engine functions load")
{
	for (char const * const name : {"hill.lua", "savetest.lua", "unitshield.lua", "apitest.lua", "choices.lua"}) {
		MatchType match({{name, Example(name)}});
		CHECK_MESSAGE(match.IsLoaded, match.Error);
	}
}


TEST_CASE("functions that could differ between machines or reach the system are missing")
{
	for (char const * const name : {"os", "io", "debug", "package", "require", "load", "loadfile", "dofile",
		"loadstring", "collectgarbage", "coroutine", "pcall", "xpcall", "next", "rawget", "rawset", "rawequal",
		"rawlen", "_G", "utf8", "warn"}) {
		CHECK_MESSAGE(Run("print(type(" + std::string(name) + "))") == "nil", name);
	}
	for (char const * const name : {"math.random", "math.randomseed", "math.sin", "math.sqrt", "math.pi", "string.dump",
		"string.match", "string.gmatch", "string.gsub", "string.pack", "string.unpack", "table.move", "('').gsub", "('').match"}) {
		CHECK_MESSAGE(Run("print(type(" + std::string(name) + "))") == "nil", name);
	}
}


TEST_CASE("addresses, weak tables and finalizers are not available")
{
	CHECK(Run("print(tostring({}), tostring(print))") == "table function");
	CHECK(Run("print(string.format('%s', {}))") == "table");
	CHECK(Contains(Run("print(string.format('%p', {}))"), "invalid conversion"));
	CHECK(Contains(Run("setmetatable({}, { __gc = function() end })"), "__gc is not available"));
	CHECK(Contains(Run("setmetatable({}, { __mode = 'k' })"), "__mode is not available"));
	CHECK(Run("print(getmetatable(''), getmetatable(state))") == "false false");
	CHECK(Run("print(0/0, -(0/0))") == "nan nan");
}


TEST_CASE("pairs visits keys in order and refuses objects as keys")
{
	CHECK(Run("local t = { b = 1, a = 2, [3] = 3, [-1] = 4, [true] = 5 } local s = '' for k in pairs(t) do s = s .. tostring(k) .. ' ' end print(s)")
		== "true -1 3 a b ");
	CHECK(Run("local t = { a = 1, b = 2, c = 3 } local s = '' for k in pairs(t) do t.b = nil s = s .. k end print(s)") == "ac");
	CHECK(Contains(Run("for k in pairs({ [{}] = 1 }) do end"), "use an object's .id"));
	CHECK(Contains(Run("for k in pairs({ [1.5] = 1 }) do end"), "use an object's .id"));
}


// Lua places such keys by their address, which reaches scripts through the length of a list.
TEST_CASE("objects, tables and functions cannot be stored as table keys")
{
	CHECK(Contains(Run("local t = {} t[{}] = 1"), "a table key can't be a table; use an object's .id"));
	CHECK(Contains(Run("local t = { [print] = 1 }"), "a table key can't be a function"));
	CHECK(Contains(Run("local t = {} t[function() end] = 1"), "a table key can't be a function"));
	CHECK(Contains(Run("local t = {} t[game.houses()[1]] = 1"), "a table key can't be a"));
	CHECK(Contains(Run("local t = setmetatable({}, { __newindex = {} }) t[{}] = 1"), "a table key can't be a table"));
	CHECK(Run("local t = {} t[game.houses()[1].id] = 1 t.a = 2 t[true] = 3 local n = 0 for k in pairs(t) do n = n + 1 end print(n)") == "3");
}


TEST_CASE("table.sort keeps the order of equal values and leaves the list alone when a comparison fails")
{
	CHECK(Run("local t = { 5, 3, 9, 1, 3, 7, 2 } table.sort(t) print(table.concat(t, ' '))") == "1 2 3 3 5 7 9");
	CHECK(Run("local t = { 5, 3, 9, 1 } table.sort(t, function(a, b) return a > b end) print(table.concat(t, ' '))") == "9 5 3 1");
	CHECK(Run("local t = {} table.sort(t) t[1] = 4 table.sort(t) print(#t, t[1])") == "1 4");
	CHECK(Run("local t = { 'b', 'a', 'B' } table.sort(t) print(table.concat(t))") == "Bab");
	CHECK(Contains(Run("table.sort({ 1, 'a' })"), "attempt to compare"));
	CHECK(Contains(Run("table.sort({ 1, 2 }, 5)"), "function expected"));
	CHECK(Contains(Run("table.insert(setmetatable({}, { __len = function() return math.maxinteger end }), 1, 2)"), "ran too long"));
	CHECK(Contains(Run("table.sort(setmetatable({}, { __len = function() return math.maxinteger end }))"), "too long"));

	// Lists of every length up to 70 and one long list, with many equal keys.
	CHECK(Run("local seed, bad = 1, 0 "
		"local function check(n) "
		"  local t = {} "
		"  for i = 1, n do seed = (seed * 1103515245 + 12345) % 2147483648 t[i] = { key = seed // 65536 % 7, id = i } end "
		"  table.sort(t, function(a, b) return a.key < b.key end) "
		"  if #t ~= n then bad = bad + 1 end "
		"  for i = 2, n do local a, b = t[i - 1], t[i] "
		"    if a.key > b.key or a.key == b.key and a.id >= b.id then bad = bad + 1 end end "
		"end "
		"for n = 0, 70 do check(n) end check(1000) print(bad)", LimitsType{.HandlerInstructions = 1000000}) == "0");

	MatchType match({{"t.lua", "on('match_start', function() state.t = { 3, 1, 2 } end) "
		"on('trigger', function() table.sort(state.t, function(a, b) error('stop') end) end) "
		"on('trigger', function() print(table.concat(state.t, ' ')) end)"}});
	match.Start();
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Host.Has_Line("3 1 2"));
}


TEST_CASE("text functions follow no locale and find has no patterns")
{
	CHECK(Run("print(('MiXed 9'):upper(), ('MiXed 9'):lower())") == "MIXED 9 mixed 9");
	CHECK(Run("print(('a.b.c'):find('.', 1), ('a.b.c'):find('.', 3), ('abc'):find('x'))") == "2 4 nil");
	CHECK(Run("print(('abc'):find('', 4), ('abc'):find('c', -1))") == "4 3 3");
	CHECK(Contains(Run("('abc'):find('b', 1, false)"), "patterns are not available"));
	CHECK(Run("print(('ab'):rep(3, '-'))") == "ab-ab-ab");
}


TEST_CASE("runaway scripts are stopped")
{
	CHECK(Contains(Run("while true do end"), "ran too long"));
	CHECK(Contains(Run("local function f() return f() end f()"), "ran too long"));
	CHECK(Contains(Run("local function f() return 1 + f() end f()"), "ran too long"));
	CHECK(Contains(Run("local s = 'x' while true do s = s .. s end"), "text is longer than"));
	CHECK(Contains(Run("print(('x'):rep(1000000000))"), "text is longer than"));
	CHECK(Contains(Run("print(('x'):rep(0x7fffffffffffffff))"), "text is longer than"));
	CHECK(Contains(Run("local t = {} for i = 1, 5000 do t[i] = i end while true do table.insert(t, 1, 0) end"), "ran too long"));
	CHECK(Contains(Run("table.unpack({}, 1, 0x7fffffffffffffff)"), "ran too long"));
	CHECK(Contains(Run("table.concat({}, '', -0x7fffffffffffffff, 0x7fffffffffffffff)"), "ran too long"));
	CHECK(Contains(Run("local s = ('a'):rep(8000) while true do s:find(('a'):rep(4000) .. 'b') end"), "ran too long"));
}


TEST_CASE("an endless loop stops at the same instruction every time")
{
	auto const count = [](void) {
		MatchType match({{"t.lua", "on('match_start', function() while true do state.n = (state.n or 0) + 1 end end)"}});
		match.Start();
		return(match.Runtime->Describe_State().front());
	};
	std::string const first = count();
	CHECK(first != "t.lua state = {}");
	for (int repeat = 0; repeat < 5; repeat++) {
		CHECK(count() == first);
	}
}


TEST_CASE("using too much memory stops the scripts and names one")
{
	LimitsType limits;
	limits.Memory = 2 * 1024 * 1024;
	limits.HandlerInstructions = 100000000;
	MatchType match({{"greedy.lua", "on('match_start', function() local t = {} while true do t[#t + 1] = { #t } end end)"}}, limits);
	match.Start();
	CHECK(Contains(match.Runtime->Stop_Reason(), "greedy.lua"));
	match.Frame();
	CHECK(match.Runtime->Before_Damage(1, 0, 10, "HE") == 10);
}


TEST_CASE("scripts that stopped stay stopped after a load, and change the checksum")
{
	LimitsType limits;
	limits.QueuedEvents = 1;
	std::vector<SourceType> const sources = {{"t.lua", "on('trigger', function() print('ran') end)"}};
	MatchType match(sources, limits);
	MatchType running(sources, limits);
	Trigger(running, 1);
	Trigger(match, 1);
	CHECK(match.Runtime->Checksum(1) == running.Runtime->Checksum(1));
	Trigger(match, 2);
	CHECK(match.Runtime->Checksum(1) != running.Runtime->Checksum(1));

	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);
	MatchType loaded(sources, limits);
	std::string error;
	REQUIRE(loaded.Runtime->Restore(bytes, error));
	CHECK(loaded.Runtime->Stop_Reason() == match.Runtime->Stop_Reason());
	loaded.Frame();
	CHECK(loaded.Host.Lines.empty());
}


TEST_CASE("the shield example lowers damage near a generator")
{
	MatchType match({{"shields.lua", Example("shields.lua")}});
	REQUIRE_MESSAGE(match.IsLoaded, match.Error);
	int const covered = match.Host.Spawn("TITAN", 0, {3, 3});
	int const outside = match.Host.Spawn("TITAN", 0, {30, 3});
	int const enemy = match.Host.Spawn("TITAN", 1, {4, 3});
	match.Host.Spawn("GAPILE", 0, {1, 1});
	CHECK(match.Runtime->Before_Damage(covered, 0, 40, "HE") == 30);
	CHECK(match.Runtime->Before_Damage(outside, 0, 40, "HE") == 40);
	CHECK(match.Runtime->Before_Damage(enemy, 0, 40, "HE") == 40);
	CHECK(match.Host.Lines.empty());
}


TEST_CASE("handlers run by priority, then script order, then registration order")
{
	MatchType match({
		{"a.lua", "on('trigger', function() print('a1') end) on('trigger', function() print('a2') end) on('trigger', function() print('low') end, { priority = -1 })"},
		{"b.lua", "on('trigger', function() print('b1') end) on('trigger', function() print('first') end, { priority = 5 })"},
	});
	match.Start();
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Host.Lines == std::vector<std::string>{"b.lua: first", "a.lua: a1", "a.lua: a2", "b.lua: b1", "a.lua: low"});
}


TEST_CASE("a failing handler does not stop the others and is switched off after five errors")
{
	MatchType match({
		{"bad.lua", "on('trigger', function() error('boom') end)"},
		{"good.lua", "on('trigger', function(e) state.n = (state.n or 0) + e.number end)"},
	});
	match.Start();
	for (int count = 0; count < 8; count++) {
		Trigger(match, 1);
		match.Frame();
	}
	CHECK(match.Host.Lines.size() == 5);
	CHECK(Contains(match.Host.Lines.front(), "bad.lua:1: boom"));
	CHECK(Contains(match.Host.Lines.back(), "switched off"));
	CHECK(match.Runtime->Describe_State().back() == "good.lua state.n = 8");
}


TEST_CASE("one handler cannot change what the next one sees, or another script's functions")
{
	MatchType match({
		{"a.lua", "string.format = nil shared = 1 on('trigger', function(e) e.number = 99 end)"},
		{"b.lua", "on('trigger', function(e) print(e.number, type(string.format), shared) end)"},
	});
	match.Start();
	Trigger(match, 7);
	match.Frame();
	CHECK(match.Host.Lines.front() == "b.lua: 7 function nil");
}


TEST_CASE("subscriptions switch off and on at once")
{
	MatchType match({{"t.lua", R"(
		local second
		on('trigger', function(e) if e.number == 1 then second:off() else second:resume() end end)
		second = on('trigger', function() print('second') end)
	)"}});
	match.Start();
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Host.Lines.empty());
	Trigger(match, 2);
	match.Frame();
	CHECK(match.Host.Lines.size() == 1);
}


TEST_CASE("events that scripts cause wait for the next frame")
{
	MatchType match({{"t.lua", "on('created', function(e) world.spawn('X', { house = e.house, cell = { x = 1, y = 1 } }) end)"}});
	match.Start();
	match.Host.Spawn("X", 0, {1, 1});
	for (int count = 2; count < 10; count++) {
		match.Frame();
		CHECK(int(match.Host.Objects.size()) == count);
	}
}


TEST_CASE("the frame limit moves work to the next frame without losing or repeating any")
{
	LimitsType limits;
	limits.FrameInstructions = 1000;
	MatchType match({{"t.lua", R"(
		local function busy(name) for i = 1, 2000 do end state[name] = (state[name] or 0) + 1 end
		on('trigger', function() busy('a') end)
		on('trigger', function() busy('b') end)
		on('trigger', function() busy('c') end)
	)"}}, limits);
	match.Start();
	Trigger(match, 1);
	Trigger(match, 2);
	match.Frame();
	CHECK(match.Runtime->Describe_State() == std::vector<std::string>{"t.lua state.a = 1"});
	for (int count = 0; count < 10; count++) {
		match.Frame();
	}
	CHECK(match.Runtime->Describe_State() == std::vector<std::string>{"t.lua state.a = 2", "t.lua state.b = 2", "t.lua state.c = 2"});
}


TEST_CASE("too many waiting events stop the scripts")
{
	LimitsType limits;
	limits.QueuedEvents = 10;
	MatchType match({{"t.lua", "on('trigger', function() end)"}}, limits);
	REQUIRE(match.IsLoaded);
	for (int count = 0; count < 11; count++) {
		Trigger(match, count);
	}
	CHECK(Contains(match.Runtime->Stop_Reason(), "t.lua"));
}


TEST_CASE("damage changes combine the same way in any script order")
{
	SourceType const shield = {"shield.lua", "on('before_damage', function(e) if e.target:type() == 'SHIELDGEN' then e:add(-5) end end)"};
	SourceType const armor = {"armor.lua", "on('before_damage', function(e) if e.target:house():credits() >= 1000 then e:percent(-50) end end)"};
	SourceType const extra = {"extra.lua", "on('before_damage', function(e) e:percent(7) e:add(e.amount // 9) end)"};
	std::vector<SourceType> sources = {shield, armor};
	auto const damage = [](std::vector<SourceType> const & order, int amount) {
		MatchType match(order);
		REQUIRE_MESSAGE(match.IsLoaded, match.Error);
		int const target = match.Host.Spawn("SHIELDGEN", 0, {1, 1});
		int const result = match.Runtime->Before_Damage(target, 0, amount, "HE");
		CHECK(match.Host.Lines.empty());
		return(result);
	};
	CHECK(damage(sources, 40) == 17);

	sources = {armor, extra, shield};
	int const expected = damage(sources, 77);
	while (std::next_permutation(sources.begin(), sources.end(), [](SourceType const & a, SourceType const & b) {return(a.Name < b.Name);})) {
		CHECK(damage(sources, 77) == expected);
	}
}


TEST_CASE("damage limits, canceling and failures")
{
	auto const damage = [](std::string const & body, int amount) {
		MatchType match({{"t.lua", "on('before_damage', function(e) " + body + " end)"}});
		REQUIRE_MESSAGE(match.IsLoaded, match.Error);
		return(match.Runtime->Before_Damage(match.Host.Spawn("X", 0, {1, 1}), 0, amount, "HE"));
	};
	CHECK(damage("e:cancel()", 40) == 0);
	CHECK(damage("e:percent(-150)", 40) == 0);
	CHECK(damage("e:add(-100)", 40) == 0);
	CHECK(damage("e:percent(math.maxinteger) e:add(math.maxinteger)", 40) == INT32_MAX);
	CHECK(damage("e:add(5) error('late')", 40) == 40);
	CHECK(damage("e.target:set_health(1) e:cancel()", 40) == 40);
}


TEST_CASE("damage from a script's own change asks the handlers again")
{
	MatchType match({{"t.lua", R"(
		on('trigger', function() for _, o in ipairs(world.objects_near({ x = 1, y = 1 }, 5)) do o:destroy() end end)
		on('before_damage', function(e) if e.target:type() == 'HERO' then e:cancel() end end)
	)"}});
	match.Start();
	match.Host.Spawn("HERO", 0, {1, 1});
	match.Host.Spawn("TITAN", 0, {2, 1});
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Host.Lines.empty());
	CHECK(match.Host.Objects.size() == 1);
	CHECK(match.Host.Objects.begin()->second.Type == "HERO");
}


TEST_CASE("a damage event kept for later cannot change damage")
{
	MatchType match({{"t.lua", R"(
		local kept
		on('before_damage', function(e) kept = e end)
		on('trigger', function() kept:cancel() end)
	)"}});
	match.Start();
	match.Runtime->Before_Damage(match.Host.Spawn("X", 0, {1, 1}), 0, 5, "HE");
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Host.Has_Line("only be changed while"));
}


TEST_CASE("dead objects give a script error")
{
	CHECK(Run("print(game.object(5):is_valid())") == "false");
	CHECK(Contains(Run("game.object(5):health()"), "object 5 no longer exists"));
	CHECK(Contains(Run("local o = world.spawn('X', { house = game.house(0), cell = { x = 1, y = 1 } }) o:destroy() o:set_health(5)"), "no longer exists"));
	CHECK(Run("local o = world.spawn('X', { house = game.house(0), cell = { x = 1, y = 1 } }) print(o == game.object(o.id), o:type(), o:cell().x, o:house().id)")
		== "true X 1 0");
	CHECK(Run("print(world.spawn('X', { house = game.house(0), cell = { x = -1, y = 1 } }), game.house(9))") == "nil nil");
	CHECK(Run("print(game.object(5), game.house(1))") == "object 5 house 1");
	CHECK(Run("print(game.object(1) == game.house(1), game.house(1) == game.house(1), game.house(1) == game.house(0))") == "false true false");
	CHECK(Contains(Run("game.house(0).health(game.house(0))"), "nil value"));
}


TEST_CASE("state keeps plain data only, and says what is wrong")
{
	CHECK(Run("state.a = { 1, 2, { x = true } } print(#state.a, state.a[3].x, type(state.a))") == "3 true table");
	CHECK(Run("state.list = {} for i = 1, 5 do table.insert(state.list, i * 2) end table.remove(state.list, 1) print(table.concat(state.list, ','))") == "4,6,8,10");
	CHECK(Run("state.t = { 3, 1, 2 } table.sort(state.t) local s = '' for i, v in ipairs(state.t) do s = s .. v end print(s)") == "123");
	CHECK(Run("state.t = { { n = 2 }, { n = 1 } } table.sort(state.t, function(a, b) return a.n < b.n end) print(state.t[1].n, state.t[2].n)") == "1 2");
	CHECK(Run("state.t = { 1 } local t = state.t state.t = t t[2] = 5 print(#state.t)") == "2");
	CHECK(Contains(Run("state.f = print"), "a function can't be saved"));
	CHECK(Contains(Run("state.f = 1.5"), "only whole numbers"));
	CHECK(Contains(Run("state.o = game.object(1)"), "save its .id"));
	CHECK(Contains(Run("local t = {} t.t = t state.t = t"), "contains itself"));
	CHECK(Contains(Run("state.t = setmetatable({}, {})"), "metatable"));
	CHECK(Contains(Run("state[game.object(1)] = 1"), "a key in state"));
	CHECK(Contains(Run("state.t = {} local t = state.t state.t = nil t.x = 1"), "was removed from state"));
	CHECK(Contains(Run("state = {}"), "state can't be replaced"));
	CHECK(Contains(Run("count = 1"), "can't change during a match"));

	LimitsType limits;
	limits.StateEntries = 100;
	CHECK(Contains(Run("for i = 1, 200 do state[i] = i end", limits), "more than 100 values"));
	CHECK(Run("for i = 1, 1000 do state.t = { 1, 2, 3 } end print('ok')", limits) == "ok");
}


TEST_CASE("the game can add methods, fields and functions")
{
	CHECK(Run("print(game.object(5):kind())") == "vehicle");
	CHECK(Run("local t = rules.type(7) print(t.cost, t:twice(), t.id, t.missing)") == "700 14 7 nil");
	CHECK(Run("rules.type(7).cost = 1").find("index a type value") != std::string::npos);
	CHECK(Run("print(#getmetatable('').__index)").find("t.lua") != std::string::npos);

	MatchType match({{"t.lua", "rules.live()"}});
	CHECK_FALSE(match.IsLoaded);
	CHECK(match.Error.find("can't be read while scripts load") != std::string::npos);
}


TEST_CASE("rules values become numbers, true, false or text")
{
	CHECK(Run("local v = rules.value print(v('200') + 1, v('-5'), v('Yes'), v('false'), v('1.5'), v('Heavy Armor'))")
		== "201 -5 true false 1.5 Heavy Armor");
	CHECK(Run("local v = rules.value print(type(v('99999999999999999999')), type(v('12x')), type(v('')))") == "string string string");
}


TEST_CASE("objects and houses hold data that follows the rules of state")
{
	std::string const spawn = "local o = world.spawn('A', { house = game.house(0), cell = { x = 3, y = 4 } }) ";
	CHECK(Run(spawn + "o.data.shield = 5 local same = game.object(o.id) same.data.shield = same.data.shield + 1 print(o.data.shield)") == "6");
	CHECK(Run(spawn + "o.data = { a = { b = 2 } } o.data.a.b = o.data.a.b + 1 print(o.data.a.b, o.data.none)") == "3 nil");
	CHECK(Run(spawn + "o.data.a = 1 o.data = nil print(o.data.a)") == "nil");
	CHECK(Run("game.house(0).data.points = 3 print(game.house(0).data.points, game.house(1).data.points)") == "3 nil");
	CHECK(Run(spawn + "o.data.friend = o").find("save its .id") != std::string::npos);
	CHECK(Run(spawn + "o.data = 5").find("data must be a table") != std::string::npos);
	CHECK(Run(spawn + "o.shield = 5").find("only .data can be set") != std::string::npos);
	CHECK(Run(spawn + "local d = o.data o.data = {} d.x = 1").find("was removed") != std::string::npos);
	CHECK(Run("game.object(5).data.x = 1").find("no longer exists") != std::string::npos);

	LimitsType limits;
	limits.StateEntries = 10;
	CHECK(Run(spawn + "for i = 1, 11 do o.data[i] = i end", limits).find("more than 10 values") != std::string::npos);
	CHECK(Run(spawn + "o.data = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }", limits).find("more than 10 values") != std::string::npos);
	CHECK(Run(spawn + "for i = 1, 100 do o.data = { i, i } end print(#o.data)", limits) == "2");
}


TEST_CASE("each script has its own data for an object")
{
	std::string const text = "on('created', function(e) e.object.data.shield = NUMBER end) "
		"on('damaged', function(e) print(e.target.data.shield) end)";
	std::string first = text;
	std::string second = text;
	first.replace(first.find("NUMBER"), 6, "1");
	second.replace(second.find("NUMBER"), 6, "2");
	MatchType match({{"a.lua", first}, {"b.lua", second}});
	match.Start();
	int const id = match.Host.Spawn("A", 0, CellType{1, 1});
	match.Frame();
	match.Host.Damage(id, 0, 10);
	match.Frame();
	CHECK(match.Host.Lines == std::vector<std::string>{"a.lua: 1", "b.lua: 2"});
}


TEST_CASE("a map trigger reaches the scripts with its name")
{
	MatchType match({{"t.lua", "on('trigger', function(e) print(e.name, e.code, e.house.id, e.object, e.cell and e.cell.x) end)"}});
	match.Start();
	EventType event;
	event.Kind = EventKind::TRIGGER;
	event.Fields.emplace_back("name", std::string("Ambush"));
	event.Fields.emplace_back("code", std::string("01000007"));
	event.Fields.emplace_back("house", HouseType{1});
	match.Runtime->Queue(event);
	event.Fields.emplace_back("cell", CellType{4, 5});
	match.Runtime->Queue(event);
	match.Frame();
	CHECK(match.Host.Lines == std::vector<std::string>{"t.lua: Ambush 01000007 1 nil nil", "t.lua: Ambush 01000007 1 nil 4"});
}


TEST_CASE("data ends with its object, after the destroyed event")
{
	MatchType match({{"t.lua", "on('created', function(e) e.object.data = { shield = 7, list = { 1, 2 } } end) "
		"on('destroyed', function(e) print('lost', e.data.shield, e.data.none) end)"}});
	match.Start();
	std::vector<std::uint8_t> empty;
	match.Runtime->Save(empty);

	int const killed = match.Host.Spawn("A", 0, CellType{1, 1});
	int const sold = match.Host.Spawn("A", 0, CellType{1, 1});
	match.Frame();
	CHECK(match.Runtime->Describe_State().size() == 7);

	match.Host.Damage(killed, 0, 1000);
	CHECK(match.Runtime->Describe_State().size() == 7);
	match.Host.Objects.erase(sold);
	match.Frame();
	CHECK(match.Host.Has_Line("lost 7 nil"));
	CHECK(match.Runtime->Describe_State().size() == 1);
}


TEST_CASE("data moves to the object that replaces another")
{
	MatchType match({{"t.lua", "on('created', function(e) if e.object:type() == 'MCV' then e.object.data.name = 'first' "
		"else print(e.object.data.name) end end)"}});
	match.Start();
	int const vehicle = match.Host.Spawn("MCV", 0, CellType{1, 1});
	match.Frame();
	int const building = match.Host.Spawn("YARD", 0, CellType{1, 1});
	match.Runtime->Move_Object_Data(vehicle, building);
	match.Host.Objects.erase(vehicle);
	match.Frame();
	CHECK(match.Host.Has_Line("t.lua: first"));
	CHECK(match.Runtime->Describe_State().back() == "t.lua object " + std::to_string(building) + ".name = \"first\"");
}


TEST_CASE("a shield kept in data absorbs damage, also after a load")
{
	std::vector<SourceType> const sources = {{"t.lua", R"(
on("created", function(e) e.object.data.shield = 25 game.house(0).data.units = (game.house(0).data.units or 0) + 1 end)
on("before_damage", function(e)
  local shield = e.target.data.shield or 0
  local absorbed = math.min(shield, e.amount)
  e.target.data.shield = shield - absorbed
  e:add(-absorbed)
end)
on("damaged", function(e) print(e.target:health(), e.target.data.shield, game.house(0).data.units) end)
)"}};
	MatchType match(sources);
	match.Start();
	int const id = match.Host.Spawn("A", 0, CellType{1, 1});
	match.Frame();
	match.Host.Damage(id, 0, 10);
	CHECK(match.Host.Objects.at(id).Health == 100);

	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);
	MatchType loaded(sources);
	loaded.Host.Objects = match.Host.Objects;
	loaded.Host.FrameNumber = match.Host.FrameNumber;
	std::string error;
	REQUIRE_MESSAGE(loaded.Runtime->Restore(bytes, error), error);

	for (MatchType * const each : {&match, &loaded}) {
		each->Host.Damage(id, 0, 20);
		each->Frame();
		CHECK(each->Host.Lines == std::vector<std::string>{"t.lua: 95 0 1"});
	}
	CHECK(match.Runtime->Checksum(64) == loaded.Runtime->Checksum(64));
}


TEST_CASE("cells have methods and are saved as plain tables")
{
	std::string const spawn = "local o = world.spawn('A', { house = game.house(0), cell = { x = 3, y = 4 } }) local c = o:cell() ";
	CHECK(Run(spawn + "print(c.x, c.y, c:sum())") == "3 4 7");
	CHECK(Run(spawn + "state.spot = c print(state.spot.x, state.spot.y, state.spot.sum)") == "3 4 nil");
	CHECK(Run("state.spot = setmetatable({}, {})").find("metatable") != std::string::npos);
	CHECK(Run(spawn + "setmetatable(c, nil)").find("t.lua") != std::string::npos);

	// A cell, a timer's data and an ID all come back from a save.
	std::vector<SourceType> const sources = {{"t.lua",
		"on('match_start', function() " + spawn + "state.spot = c state.id = o.id after(2, 'look', { spot = c }) end) "
		"timer('look', function(d) print(d.spot.x + state.spot.y, game.object(state.id):cell():sum()) end)"}};
	MatchType match(sources);
	match.Start();
	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);

	MatchType loaded(sources);
	loaded.Host.Objects = match.Host.Objects;
	loaded.Host.FrameNumber = match.Host.FrameNumber;
	std::string error;
	REQUIRE_MESSAGE(loaded.Runtime->Restore(bytes, error), error);
	for (int frame = 0; frame < 3; frame++) {
		match.Frame();
		loaded.Frame();
	}
	CHECK(match.Host.Has_Line("t.lua: 7 7"));
	CHECK(loaded.Host.Lines == match.Host.Lines);
	CHECK(loaded.Runtime->Checksum(9) == match.Runtime->Checksum(9));
}


TEST_CASE("registering and changing the game follow the phase")
{
	CHECK(Contains(Run("on('trigger', print)"), "only while the script loads"));
	CHECK(Contains(Run("timer('x', print)"), "only while the script loads"));
	CHECK(Contains(Run("after(5, 'nope')"), "no timer named"));
	for (char const * const text : {"after(1, 'x')", "random(1, 2)", "world.spawn('X', { house = game.house(0), cell = { x = 1, y = 1 } })",
		"on('typo', print)", "syntax error here", "timer('a', print) timer('a', print)", "while true do end"}) {
		MatchType match({{"t.lua", text}});
		CHECK_MESSAGE(!match.IsLoaded, text);
		CHECK_MESSAGE(Contains(match.Error, "t.lua:1:"), match.Error);
	}
	CHECK_FALSE(MatchType({{"t.lua", "\x1bLua"}}).IsLoaded);
	CHECK_FALSE(MatchType({{"t.lua", ""}, {"t.lua", ""}}).IsLoaded);
}


TEST_CASE("timers run in order and can be canceled")
{
	MatchType match({{"t.lua", R"(
		timer('say', function(data) print(game.frame(), data) end)
		on('match_start', function()
			after(3, 'say', 'c') after(1, 'say', 'a') after(3, 'say', 'd')
			local id = after(2, 'say', 'b')
			print(cancel(id), cancel(id))
		end)
	)"}});
	match.Start();
	for (int count = 0; count < 5; count++) {
		match.Frame();
	}
	CHECK(match.Host.Lines == std::vector<std::string>{"t.lua: true false", "t.lua: 1 a", "t.lua: 3 c", "t.lua: 3 d"});
}


TEST_CASE("the recent calls name the script and line")
{
	MatchType match({{"t.lua", "on('match_start', function()\n  game.house(0):add_credits(5)\nend)"}});
	match.Start();
	CHECK(match.Runtime->Recent_Calls() == std::vector<std::string>{"frame 0  t.lua:2  add_credits 0 5"});
}


TEST_CASE("a match continues with the same checksums after a save at any frame")
{
	for (int const saved : {1, 2, 17, 64, 65, 130, 201}) {
		MatchType original({{"busy.lua", BUSY}, {"bounty.lua", Example("bounty.lua")}});
		original.Start();
		Play(original, saved);

		std::vector<std::uint8_t> bytes;
		original.Runtime->Save(bytes);

		MatchType loaded(original.Sources);
		REQUIRE(loaded.IsLoaded);
		loaded.Host = original.Host;
		loaded.Host.Runtime = loaded.Runtime.get();
		std::string error;
		REQUIRE_MESSAGE(loaded.Runtime->Restore(bytes, error), error);

		CHECK(Play(original, 200) == Play(loaded, 200));
		CHECK(original.Runtime->Describe_State() == loaded.Runtime->Describe_State());
		CHECK(original.Host.Lines == loaded.Host.Lines);
	}
}


TEST_CASE("a save with other scripts or damaged data is refused and changes nothing")
{
	MatchType match({{"busy.lua", BUSY}});
	match.Start();
	Play(match, 100);
	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);
	std::string error;

	MatchType changed({{"busy.lua", std::string(BUSY) + "\n"}});
	CHECK_FALSE(changed.Runtime->Restore(bytes, error));
	CHECK(Contains(error, "different version of busy.lua"));

	std::vector<std::uint8_t> before;
	MatchType target({{"busy.lua", BUSY}});
	target.Runtime->Save(before);
	for (std::size_t size = 0; size < bytes.size(); size += 7) {
		REQUIRE_FALSE(target.Runtime->Restore(std::span(bytes).first(size), error));
	}
	std::vector<std::uint8_t> after;
	target.Runtime->Save(after);
	CHECK(before == after);

	// Damaged bytes may still read as valid data, but must never crash.
	for (std::size_t index = 0; index < bytes.size(); index++) {
		std::vector<std::uint8_t> damaged = bytes;
		damaged[index] ^= 0xFF;
		MatchType victim({{"busy.lua", BUSY}});
		victim.Runtime->Restore(damaged, error);
		victim.Host.FrameNumber = 101;
		victim.Frame();
	}
}


TEST_CASE("match_loaded runs once after a load")
{
	SourceType const source = {"t.lua", "on('match_loaded', function() print('loaded', state.x) end) on('match_start', function() state.x = 4 end)"};
	MatchType match({source});
	match.Start();
	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);
	MatchType loaded({source});
	std::string error;
	REQUIRE(loaded.Runtime->Restore(bytes, error));
	loaded.Frame();
	loaded.Frame();
	CHECK(loaded.Host.Lines == std::vector<std::string>{"t.lua: loaded 4"});
}


TEST_CASE("a difference in one machine's data reaches the checksum")
{
	MatchType first({{"busy.lua", BUSY}});
	MatchType second({{"busy.lua", BUSY}});
	first.Start();
	second.Start();
	CHECK(Play(first, 100) == Play(second, 100));
	second.Host.Seed++;
	CHECK(Play(first, 100) != Play(second, 100));
}


// Asks both houses and prints every answer and press.
char const * const PROMPTS = R"(
on("match_start", function()
	for _, house in ipairs(game.houses()) do
		house:ask("one", { text = "First?", answers = { { id = "a", text = "Aa" }, { id = "b", text = "Bb" }, { id = "c", text = "Cc" } }, default = "b", frames = 5 })
		house:ask("two", { text = "Second?", answers = { { id = "x", text = "Xx" }, { id = "y", text = "Yy" } } })
	end
	game.house(0):add_button("go", { text = "Go", tip = "Goes" })
end)
on("answer", function(e) print(e.house.id, e.question, e.answer, e.by) end)
on("button", function(e) print("pressed", e.button) end)
)";


std::vector<std::string> Lines_With(MatchType const & match, std::string const & start)
{
	std::vector<std::string> found;
	for (std::string const & line : match.Host.Lines) {
		if (line.starts_with("t.lua: " + start)) {
			found.push_back(line.substr(7));
		}
	}
	return(found);
}


TEST_CASE("a player answers one question at a time, and a late or forged click does nothing")
{
	MatchType match({{"t.lua", PROMPTS}});
	match.Start();
	PanelType const first = match.Runtime->Panel(0);
	CHECK(first.Text == "First?");
	CHECK(first.Answers == std::vector<std::string>{"Aa", "Bb", "Cc"});
	CHECK(first.Frames == 5);
	REQUIRE(first.Question != 0);

	CHECK_FALSE(match.Runtime->Press(1, first.Question, 0));
	CHECK_FALSE(match.Runtime->Press(0, first.Question, 3));
	CHECK_FALSE(match.Runtime->Press(0, first.Question, -1));
	CHECK_FALSE(match.Runtime->Press(0, 9999, 0));
	CHECK(match.Runtime->Press(0, first.Question, 2));
	CHECK_FALSE(match.Runtime->Press(0, first.Question, 0));
	CHECK(match.Runtime->Panel(0).Question == 0);
	match.Frame();
	CHECK(Lines_With(match, "0 ") == std::vector<std::string>{"0 one c player"});

	PanelType const second = match.Runtime->Panel(0);
	CHECK(second.Text == "Second?");
	CHECK(second.Frames == 0);
	for (int frame = 0; frame < 100; frame++) {
		match.Frame();
	}
	CHECK(match.Runtime->Panel(0).Question == second.Question);
}


TEST_CASE("a question that nobody answers takes its default")
{
	MatchType match({{"t.lua", PROMPTS}});
	match.Start();
	for (int frame = 0; frame < 4; frame++) {
		CHECK(match.Runtime->Panel(0).Text == "First?");
		match.Frame();
	}
	match.Frame();
	match.Frame();
	CHECK(Lines_With(match, "0 ") == std::vector<std::string>{"0 one b timeout"});
}


TEST_CASE("a computer player answers at random from the game's own numbers")
{
	std::set<std::string> seen;
	for (unsigned seed = 1; seed <= 40; seed++) {
		MatchType match({{"t.lua", PROMPTS}});
		MatchType twin({{"t.lua", PROMPTS}});
		match.Host.Seed = seed;
		twin.Host.Seed = seed;
		for (MatchType * const each : {&match, &twin}) {
			each->Start();
			each->Frame();
			each->Frame();
			each->Frame();
		}
		std::vector<std::string> const lines = Lines_With(match, "1 ");
		REQUIRE(lines.size() == 2);
		CHECK(lines == Lines_With(twin, "1 "));
		CHECK(match.Host.Seed == twin.Host.Seed);
		seen.insert(lines[0]);
	}
	CHECK(seen == std::set<std::string>{"1 one a computer", "1 one b computer", "1 one c computer"});
}


TEST_CASE("a computer that takes over a player answers, and a defeated house gets its defaults")
{
	MatchType match({{"t.lua", PROMPTS}});
	match.Start();
	match.Host.Humans.clear();
	match.Frame();
	match.Frame();
	std::vector<std::string> const lines = Lines_With(match, "0 one");
	REQUIRE(lines.size() == 1);
	CHECK(lines[0].ends_with("computer"));

	MatchType lost({{"t.lua", PROMPTS}});
	lost.Start();
	CHECK(lost.Runtime->Panel(0).Buttons.size() == 1);
	lost.Host.Defeated.insert(0);
	lost.Frame();
	CHECK(lost.Runtime->Panel(0).Buttons.empty());
	lost.Frame();
	lost.Frame();
	CHECK(Lines_With(lost, "0 ") == std::vector<std::string>{"0 one b defeat", "0 two x defeat"});
}


TEST_CASE("a button works until it is disabled or removed, once per frame")
{
	MatchType match({{"t.lua", R"(
on("match_start", function() game.house(0):add_button("go", { text = "Go" }) end)
on("button", function(e)
	state.count = (state.count or 0) + 1
	print("pressed", state.count)
	if state.count == 2 then e.house:set_button("go", { text = "Wait", enabled = false }) end
end)
on("trigger", function() print(game.house(0):remove_button("go"), game.house(0):remove_button("go")) end)
)"}});
	match.Start();
	int const go = match.Runtime->Panel(0).Buttons.at(0).Number;
	CHECK(match.Runtime->Press(0, go, 0));
	CHECK_FALSE(match.Runtime->Press(0, go, 0));
	CHECK_FALSE(match.Runtime->Press(1, go, 0));
	match.Frame();
	CHECK(match.Runtime->Press(0, go, 0));
	match.Frame();
	CHECK_FALSE(match.Runtime->Press(0, go, 0));
	PanelType::ButtonType const expected = {go, "Wait", "", false};
	CHECK(match.Runtime->Panel(0).Buttons == std::vector<PanelType::ButtonType>{expected});
	Trigger(match, 1);
	match.Frame();
	CHECK(match.Runtime->Panel(0).Buttons.empty());
	CHECK(match.Host.Lines == std::vector<std::string>{"t.lua: pressed 1", "t.lua: pressed 2", "t.lua: true false"});
}


TEST_CASE("an answer reaches only the script that asked")
{
	std::string const ask = "on('match_start', function() game.house(0):ask('q', { text = 'T', answers = { { id = 'a', text = 'A' }, { id = 'b', text = 'B' } } }) end)"
		" on('answer', function(e) print(e.answer) end)";
	MatchType match({{"one.lua", ask}, {"two.lua", ask}});
	match.Start();
	CHECK(match.Runtime->Press(0, match.Runtime->Panel(0).Question, 0));
	match.Frame();
	CHECK(match.Runtime->Press(0, match.Runtime->Panel(0).Question, 1));
	match.Frame();
	CHECK(match.Host.Lines == std::vector<std::string>{"one.lua: a", "two.lua: b"});
}


TEST_CASE("wrong options for a question or button are errors")
{
	std::string const answers = "answers = { { id = 'a', text = 'A' }, { id = 'b', text = 'B' } }";
	std::string const house = "local h = game.house(0) ";
	CHECK(Contains(Run(house + "h:ask('q', { " + answers + " })"), "needs a text"));
	CHECK(Contains(Run(house + "h:ask('q', { text = 'T' })"), "expected a table"));
	CHECK(Contains(Run(house + "h:ask('q', { text = 'T', answers = { { id = 'a', text = 'A' } } })"), "at least 2 answers"));
	CHECK(Contains(Run(house + "h:ask('q', { text = 'T', answers = { { id = 'a', text = 'A' }, { id = 'a', text = 'B' } } })"), "two answers"));
	CHECK(Contains(Run(house + "h:ask('q', { text = 'T', default = 'z', " + answers + " })"), "not one of the answers"));
	CHECK(Contains(Run(house + "h:ask('q', { text = 'T', frames = 0, " + answers + " })"), "frames must be"));
	CHECK(Contains(Run(house + "local list = {} for i = 1, 9 do list[i] = { id = 'a' .. i, text = 'A' } end h:ask('q', { text = 'T', answers = list })"), "at most 8"));
	CHECK(Contains(Run(house + "h:ask('q', { text = ('x'):rep(501), " + answers + " })"), "text must be 1 to 500"));
	CHECK(Contains(Run(house + "h:add_button('b', { tip = 'T' })"), "a button needs a text"));
	CHECK(Contains(Run(house + "h:add_button('b', { text = 'T', enabled = 1 })"), "enabled must be"));
	CHECK(Contains(Run(house + "h:add_button('b', { text = 'T', target = 'unit' })"), "target must be \"cell\""));
	CHECK(Run(house + "local n = 0 for i = 1, 20 do if h:add_button('b' .. i, { text = 'T' }) then n = n + 1 end end print(n)") == "8");
	CHECK(Run(house + "local n = 0 for i = 1, 20 do if h:ask('q' .. i, { text = 'T', " + answers + " }) then n = n + 1 end end print(n)") == "9");
	CHECK(Run(house + "local o = { text = 'T', " + answers + " } print(h:ask('q', o), h:ask('q', o), h:cancel_question('q'), h:cancel_question('q'))") == "true false true false");
	CHECK(Run("print(game.house(0):set_button('none', { text = 'T' }))") == "false");
}


TEST_CASE("open questions, the time left and buttons survive a save")
{
	MatchType match({{"t.lua", PROMPTS}});
	match.Start();
	match.Frame();
	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);

	MatchType loaded({{"t.lua", PROMPTS}});
	std::string error;
	REQUIRE(loaded.Runtime->Restore(bytes, error));
	loaded.Host.FrameNumber = match.Host.FrameNumber;
	loaded.Host.Seed = match.Host.Seed;
	CHECK(loaded.Runtime->Panel(0) == match.Runtime->Panel(0));
	match.Host.Lines.clear();
	for (MatchType * const each : {&match, &loaded}) {
		int const go = each->Runtime->Panel(0).Buttons.at(0).Number;
		CHECK(each->Runtime->Press(0, go, 0));
		for (int frame = 0; frame < 10; frame++) {
			each->Frame();
		}
	}
	CHECK(loaded.Host.Lines == match.Host.Lines);
	CHECK(loaded.Runtime->Checksum(64) == match.Runtime->Checksum(64));

	for (std::size_t index = 0; index < bytes.size(); index++) {
		std::vector<std::uint8_t> damaged = bytes;
		damaged[index] ^= 0xFF;
		MatchType victim({{"t.lua", PROMPTS}});
		victim.Runtime->Restore(damaged, error);
		victim.Runtime->Panel(0);
		victim.Runtime->Press(0, 1, 0);
		victim.Frame();
	}
}


TEST_CASE("a button with a target gives the cell that the player clicked")
{
	MatchType match({{"t.lua", R"(
		on('match_start', function()
			local h = game.house(0)
			h:add_button('strike', { text = 'Strike', target = 'cell' })
			h:add_button('plain', { text = 'Plain', target = 'cell' })
			h:set_button('plain', { target = false })
		end)
		on('button', function(e) print(e.button, e.cell and e.cell.x, e.cell and e.cell.y) end)
	)"}});
	match.Start();
	PanelType const panel = match.Runtime->Panel(0);
	REQUIRE(panel.Buttons.size() == 2);
	CHECK(panel.Buttons[0].HasTarget);
	CHECK_FALSE(panel.Buttons[1].HasTarget);
	CHECK_FALSE(match.Runtime->Press(0, panel.Buttons[0].Number, -1));
	CHECK(match.Runtime->Press(0, panel.Buttons[0].Number, Pack_Cell({300, 127})));
	CHECK(match.Runtime->Press(0, panel.Buttons[1].Number, Pack_Cell({3, 4})));
	match.Frame();
	CHECK(match.Host.Has_Line("strike 300 127"));
	CHECK(match.Host.Has_Line("plain nil nil"));
}


constexpr char const * AREAS = R"(
on('match_start', function()
	print(world.add_area('gate', { cell = { x = 10, y = 10 }, radius = 2 }))
	world.add_area('yard', { from = { x = 25, y = 25 }, to = { x = 20, y = 20 } })
end)
on('area_entered', function(e) print('in', e.area, e.object.id, e.house.id) end)
on('area_left', function(e) print('out', e.area, e.object.id, e.house.id, e.object:is_valid()) end)
)";


TEST_CASE("areas tell which units enter and leave")
{
	MatchType match({{"t.lua", AREAS}, {"other.lua", "on('area_entered', function() print('not mine') end)"}});
	auto const run = [&](void) {
		match.Host.Lines.clear();
		for (int frame = 0; frame < 5; frame++) {
			match.Frame();
		}
		return(match.Host.Lines);
	};
	using Texts = std::vector<std::string>;
	match.Start();
	CHECK(match.Host.Has_Line("true"));
	int const tank = match.Host.Spawn("TITAN", 0, {10, 12});
	std::string const id = std::to_string(tank);
	CHECK(run() == Texts{"t.lua: in gate " + id + " 0"});
	CHECK(run().empty());

	match.Host.Objects.at(tank).House = 1;
	CHECK(run() == Texts{"t.lua: out gate " + id + " 0 true", "t.lua: in gate " + id + " 1"});
	match.Host.Objects.at(tank).Cell = {25, 20};
	CHECK(run() == Texts{"t.lua: out gate " + id + " 1 true", "t.lua: in yard " + id + " 1"});
	match.Host.Objects.erase(tank);
	CHECK(run() == Texts{"t.lua: out yard " + id + " 1 false"});
}


TEST_CASE("an area can move, end and list its units")
{
	MatchType match({{"t.lua", R"(
		on('match_start', function()
			local u = world.spawn('TITAN', { house = game.house(0), cell = { x = 5, y = 5 } })
			world.add_area('a', { cell = u:cell(), radius = 1 })
			after(10, 'move')
			after(20, 'stop')
		end)
		timer('move', function()
			print('units', #world.area_units('a'))
			world.add_area('a', { cell = { x = 6, y = 5 }, radius = 1 })
		end)
		timer('stop', function() print('end', world.remove_area('a'), world.remove_area('a'), world.area_units('a')) end)
		on('area_entered', function(e) print('in') end)
		on('area_left', function(e) print('out') end)
	)"}});
	match.Start();
	for (int frame = 0; frame < 40; frame++) {
		match.Frame();
	}
	CHECK(match.Host.Lines == std::vector<std::string>{"t.lua: in", "t.lua: units 1", "t.lua: end true false nil"});

	CHECK(Contains(Run("world.add_area('a', { radius = 1 })"), "an area needs"));
	CHECK(Contains(Run("world.add_area('a', { cell = { x = 1, y = 1 }, radius = -1 })"), "radius"));
	CHECK(Contains(Run("world.add_area('', { cell = { x = 1, y = 1 } })"), "1 to 64"));
	CHECK(Run("for i = 1, 64 do world.add_area('a' .. i, { cell = { x = 1, y = 1 } }) end "
		"print(world.add_area('b', { cell = { x = 1, y = 1 } }), world.add_area('a1', { cell = { x = 2, y = 1 } }))") == "false true");
}


TEST_CASE("power events come once per change")
{
	MatchType match({{"t.lua", "on('power_low', function(e) print('low', e.house.id) end) on('power_restored', function(e) print('back', e.house.id) end)"}});
	match.Start();
	match.Host.LowPower = {1};
	match.Frame();
	match.Frame();
	match.Host.LowPower.clear();
	match.Frame();
	match.Host.LowPower = {0};
	match.Host.Defeated = {0};
	match.Frame();
	match.Frame();
	CHECK(match.Host.Lines == std::vector<std::string>{"t.lua: low 1", "t.lua: back 1"});
}


TEST_CASE("a saved match keeps its areas and power states")
{
	MatchType match({{"t.lua", std::string(AREAS) + "on('power_low', function(e) print('low') end) on('power_restored', function(e) print('back') end)"}});
	match.Start();
	match.Host.Spawn("TITAN", 0, {10, 10});
	match.Host.LowPower = {0};
	for (int frame = 0; frame < 5; frame++) {
		match.Frame();
	}
	std::vector<std::uint8_t> bytes;
	match.Runtime->Save(bytes);

	MatchType loaded(match.Sources);
	loaded.Host = match.Host;
	loaded.Host.Runtime = loaded.Runtime.get();
	loaded.Host.Lines.clear();
	std::string error;
	REQUIRE_MESSAGE(loaded.Runtime->Restore(bytes, error), error);
	for (int frame = 0; frame < 5; frame++) {
		loaded.Frame();
	}
	CHECK(loaded.Host.Lines.empty());
	loaded.Host.LowPower.clear();
	loaded.Host.Objects.clear();
	for (int frame = 0; frame < 5; frame++) {
		loaded.Frame();
	}
	CHECK(loaded.Host.Lines.size() == 2);

	for (std::size_t size = 0; size < bytes.size(); size += 7) {
		MatchType broken(match.Sources);
		CHECK_FALSE(broken.Runtime->Restore(std::span(bytes).first(size), error));
	}
}


TEST_CASE("an event without a number can only be canceled")
{
	EventType event;
	event.Kind = EventKind::BEFORE_CRATE;
	event.Fields.emplace_back("house", HouseType{0});
	MatchType cancel({{"t.lua", "on('before_crate', function(e) e:cancel('no') end)"}});
	DecisionType const decision = cancel.Runtime->Decide(event);
	CHECK(decision.IsCanceled);
	CHECK(decision.Reason == "no");

	MatchType add({{"t.lua", "on('before_crate', function(e) e:cancel() e:percent(5) end)"}});
	CHECK_FALSE(add.Runtime->Decide(event).IsCanceled);
	CHECK(add.Host.Has_Line("this event has no number to change"));
}


TEST_CASE("before_crate lets a handler choose the content, and no other event does")
{
	EventType event;
	event.Kind = EventKind::BEFORE_CRATE;
	MatchType match({
		{"a.lua", "on('before_crate', function(e) e:choose('Money') end)"},
		{"b.lua", "on('before_crate', function(e) e:choose('Veteran') e:choose('Gas') end, { priority = 1 })"}});
	CHECK(match.Runtime->Decide(event).Choice == "Veteran");

	MatchType other({{"t.lua", "on('before_build', function(e) e:choose('Money') end)"}});
	CHECK(other.Runtime->Before_Build(0, "TANK", 5).Choice.empty());
	CHECK(other.Host.Has_Line("this event has nothing to choose"));
}


TEST_CASE("a script for a newer game stops the match with a clear message")
{
	MatchType fits({{"t.lua", "game.require_version(game.api_version)"}});
	CHECK(fits.IsLoaded);
	MatchType newer({{"t.lua", "game.require_version(game.api_version + 1)"}});
	CHECK_FALSE(newer.IsLoaded);
	CHECK(Contains(newer.Error, "this script needs version " + std::to_string(API_VERSION + 1)));
}


TEST_CASE("a sold object's data is there for the handler")
{
	MatchType match({{"t.lua", R"(
		on('created', function(e) e.object.data.name = 'Bob' end)
		on('sold', function(e) print(e.data.name, e.type) end)
	)"}});
	match.Start();
	int const id = match.Host.Spawn("TITAN", 0, {1, 1});
	match.Frame();
	EventType event;
	event.Kind = EventKind::SOLD;
	event.Fields.emplace_back("object_id", std::int64_t(id));
	event.Fields.emplace_back("type", std::string("TITAN"));
	match.Host.Objects.erase(id);
	match.Runtime->Queue(event);
	match.Frame();
	CHECK(match.Host.Has_Line("Bob TITAN"));
}


TEST_CASE("before_build changes the price or refuses the production")
{
	SourceType const rules = {"rules.lua", R"(
		on('before_build', function(e)
			if e.type == 'NUKE' and e.house:credits() < 5000 then e:cancel('You need 5000 credits') end
			if e.type == 'TANK' then e:percent(-50) end
		end)
	)"};
	SourceType const tax = {"tax.lua", "on('before_build', function(e) if e.price > 0 then e:add(100) end end)"};
	for (bool reversed : {false, true}) {
		MatchType match(reversed ? std::vector<SourceType>{tax, rules} : std::vector<SourceType>{rules, tax});
		DecisionType const tank = match.Runtime->Before_Build(0, "TANK", 700);
		CHECK(tank.Amount == 400);
		CHECK(!tank.IsCanceled);
		CHECK(match.Runtime->Before_Build(0, "JEEP", 0).Amount == 0);

		DecisionType const nuke = match.Runtime->Before_Build(0, "NUKE", 1000);
		CHECK(nuke.IsCanceled);
		CHECK(nuke.Reason == "You need 5000 credits");
	}
}


TEST_CASE("a before_build handler that fails or changes the game refuses nothing")
{
	for (std::string const body : {"e:cancel() error('stop')", "e:cancel() e.house:add_credits(1)", "e:cancel(string.rep('x', 201))"}) {
		MatchType match({{"t.lua", "on('before_build', function(e) " + body + " end)"}});
		DecisionType const decision = match.Runtime->Before_Build(0, "TANK", 700);
		CHECK(!decision.IsCanceled);
		CHECK(decision.Reason.empty());
		CHECK(decision.Amount == 700);
	}
	MatchType empty({{"t.lua", "x = 1"}});
	CHECK(empty.Runtime->Before_Build(0, "TANK", 700).Amount == 700);
}


TEST_CASE("a click on one machine alone reaches the checksum")
{
	MatchType first({{"t.lua", PROMPTS}});
	MatchType second({{"t.lua", PROMPTS}});
	first.Start();
	second.Start();
	CHECK(first.Runtime->Checksum(1) == second.Runtime->Checksum(1));
	first.Runtime->Press(0, first.Runtime->Panel(0).Question, 0);
	CHECK(first.Runtime->Checksum(1) != second.Runtime->Checksum(1));
}


// Every build must give this value. A change to the scripts, the runtime or Lua can move it;
// a value that differs between Win32 and x64 means a match between them goes out of sync.
TEST_CASE("a script in a map is put together by its line numbers")
{
	std::string text;
	std::string error;
	REQUIRE(Join_Map_Lines({{"10", "end)"}, {"2", "print('two')"}, {"1", "on('match_start', function()"}, {"4", "error('four')"}}, text, error));
	CHECK(text == "on('match_start', function()\nprint('two')\n\nerror('four')\n\n\n\n\n\nend)\n");

	MatchType match({{"map.lua", text}});
	match.Start();
	CHECK(match.Host.Has_Line("map.lua: two"));
	CHECK(match.Host.Has_Line("map.lua:4: four"));

	for (char const * const name : {"0", "-1", "x", "1x", "", " 1", "100001", "99999999999"}) {
		CHECK_FALSE(Join_Map_Lines({{name, "x = 1"}}, text, error));
		CHECK(Contains(error, "is not a line number"));
	}
	CHECK_FALSE(Join_Map_Lines({{"1", "x = 1"}, {"01", "x = 2"}}, text, error));
	CHECK(error == "line 1 is there twice");
	CHECK_FALSE(Join_Map_Lines({{"1", std::string(MAX_SCRIPT_SIZE + 1, ' ')}}, text, error));
	CHECK(error == "the script is larger than 1 MB");
}


TEST_CASE("one match gives the same checksums in every build")
{
	MatchType match({{"busy.lua", BUSY}});
	match.Start();
	std::uint64_t const result = Play(match, 3000);
	for (std::string const & line : match.Host.Lines) {
		MESSAGE(line);
	}
	CHECK(match.Host.Lines.empty());
	CHECK(result == 5171992189504826571ull);
}
