/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the runtime notices by comparing the game with how it was before: units that enter or
// leave a script's area, and houses that run out of power.

#include "script/scriptbind.h"
#include "script/scriptimpl.h"

#include <algorithm>
#include <climits>

namespace Script
{

namespace {

constexpr int MAX_AREAS = 64;
constexpr int MAX_AREA_NAME = 64;
constexpr int MAX_RADIUS = 512;
constexpr int AREA_CHECK_FRAMES = 4;


std::string Check_Area_Name(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	if (name.empty() || name.size() > MAX_AREA_NAME) {
		luaL_error(lua, "the area's name must be 1 to %d bytes long", MAX_AREA_NAME);
	}
	return(name);
}


// Returns false and pushes nothing when the option is left out.
bool Read_Cell(lua_State * lua, char const * name, CellType & cell)
{
	bool const isfound = lua_getfield(lua, 2, name) != LUA_TNIL;
	if (isfound) {
		cell = Check_Cell(lua, -1);
	}
	lua_pop(lua, 1);
	return(isfound);
}


bool Is_Inside(ImplType::AreaType const & area, CellType cell)
{
	if (area.Radius < 0) {
		return(cell.X >= area.From.X && cell.X <= area.To.X && cell.Y >= area.From.Y && cell.Y <= area.To.Y);
	}
	std::int64_t const x = std::int64_t(cell.X) - area.From.X;
	std::int64_t const y = std::int64_t(cell.Y) - area.From.Y;
	return(x * x + y * y <= std::int64_t(area.Radius) * area.Radius);
}


int World_Add_Area(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	Charge(lua, 20);
	std::string const name = Check_Area_Name(lua);
	luaL_checktype(lua, 2, LUA_TTABLE);

	ImplType::AreaType area;
	if (Read_Cell(lua, "cell", area.From)) {
		if (lua_getfield(lua, 2, "radius") != LUA_TNIL) {
			area.Radius = Check_Int(lua, -1);
		} else {
			area.Radius = 0;
		}
		lua_pop(lua, 1);
		luaL_argcheck(lua, area.Radius >= 0 && area.Radius <= MAX_RADIUS, 2, "the radius must be 0 to 512 cells");
	} else {
		CellType from;
		CellType to;
		if (!Read_Cell(lua, "from", from) || !Read_Cell(lua, "to", to)) {
			return(luaL_error(lua, "an area needs { cell = c, radius = r } or { from = a, to = b }"));
		}
		area.From = {std::min(from.X, to.X), std::min(from.Y, to.Y)};
		area.To = {std::max(from.X, to.X), std::max(from.Y, to.Y)};
	}

	impl.Begin_Change(lua, "add_area " + name + " " + Cell_Text(area.From) + " " + Cell_Text(area.To) + " " + std::to_string(area.Radius));
	ImplType::AreaKey const key(impl.CurrentScript, name);
	auto const old = impl.Areas.find(key);
	if (old != impl.Areas.end()) {
		area.Units = std::move(old->second.Units);
		old->second = std::move(area);
	} else {
		auto const count = std::count_if(impl.Areas.begin(), impl.Areas.end(), [&](auto const & entry) {return(entry.first.first == impl.CurrentScript);});
		if (count >= MAX_AREAS) {
			lua_pushboolean(lua, false);
			return(1);
		}
		impl.Areas.emplace(key, std::move(area));
	}
	lua_pushboolean(lua, true);
	return(1);
}


int World_Remove_Area(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	std::string const name = Check_Area_Name(lua);
	impl.Begin_Change(lua, "remove_area " + name);
	lua_pushboolean(lua, impl.Areas.erase(ImplType::AreaKey(impl.CurrentScript, name)) != 0);
	return(1);
}


int World_Area_Units(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	Charge(lua, 20);
	Check_Running(lua);
	auto const area = impl.Areas.find(ImplType::AreaKey(impl.CurrentScript, Check_Area_Name(lua)));
	if (area == impl.Areas.end()) {
		lua_pushnil(lua);
		return(1);
	}
	std::vector<int> ids;
	for (auto const & [id, house] : area->second.Units) {
		if (impl.Host.Is_Object(id)) {
			ids.push_back(id);
		}
	}
	return(Push_Handles(lua, OBJECT_TYPE, std::move(ids)));
}


constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"add_area", World_Add_Area},
	{"area_units", World_Area_Units},
	{"remove_area", World_Remove_Area},
	{nullptr, nullptr},
};

}


void Add_Area_Functions(lua_State * lua)
{
	luaL_setfuncs(lua, WORLD_FUNCTIONS, 0);
}


void RuntimeClass::ImplClass::Queue_Area(EventKind kind, AreaKey const & key, int unit, int house)
{
	EventType event;
	event.Kind = kind;
	event.Script = key.first;
	event.Fields.emplace_back("area", key.second);
	event.Fields.emplace_back("object", ObjectType{unit});
	event.Fields.emplace_back("house", HouseType{house});
	Queue_Event(std::move(event));
}


/// <summary>
/// Queues an event for every unit that entered or left an area since the last check. A unit
/// that changed owner inside leaves for its old house and enters for its new one.
/// </summary>
void RuntimeClass::ImplClass::Update_Areas(void)
{
	if (Areas.empty() || Host.Frame() % AREA_CHECK_FRAMES != 0) {
		return;
	}
	std::vector<HostClass::UnitType> const units = Host.Units();
	for (auto & [key, area] : Areas) {
		std::map<int, int> now;
		for (HostClass::UnitType const & unit : units) {
			if (Is_Inside(area, unit.Cell)) {
				now.emplace(unit.ID, unit.House);
			}
		}
		if (now == area.Units) {
			continue;
		}
		std::map<int, int> const before = std::exchange(area.Units, std::move(now));
		for (auto const & [id, house] : before) {
			auto const entry = area.Units.find(id);
			if (entry == area.Units.end() || entry->second != house) {
				Queue_Area(EventKind::AREA_LEFT, key, id, house);
			}
		}
		for (auto const & [id, house] : area.Units) {
			auto const entry = before.find(id);
			if (entry == before.end() || entry->second != house) {
				Queue_Area(EventKind::AREA_ENTERED, key, id, house);
			}
		}
	}
}


void RuntimeClass::ImplClass::Update_Power(void)
{
	if (Order[std::size_t(EventKind::POWER_LOW)].empty() && Order[std::size_t(EventKind::POWER_RESTORED)].empty()) {
		return;
	}
	for (int const house : Host.Houses()) {
		bool const islow = !Host.Is_House_Defeated(house) && Host.Is_House_Low_Power(house);
		if (islow == LowPower.contains(house)) {
			continue;
		}
		if (islow) {
			LowPower.insert(house);
		} else {
			LowPower.erase(house);
		}
		if (!Host.Is_House_Defeated(house)) {
			EventType event;
			event.Kind = islow ? EventKind::POWER_LOW : EventKind::POWER_RESTORED;
			event.Fields.emplace_back("house", HouseType{house});
			Queue_Event(std::move(event));
		}
	}
}


void RuntimeClass::ImplClass::Save_Watches(WriterClass & writer) const
{
	writer.Integer(std::int64_t(LowPower.size()));
	for (int const house : LowPower) {
		writer.Integer(house);
	}
	writer.Integer(std::int64_t(Areas.size()));
	for (auto const & [key, area] : Areas) {
		writer.Integer(key.first);
		writer.Text(key.second);
		writer.Integer(area.From.X);
		writer.Integer(area.From.Y);
		writer.Integer(area.To.X);
		writer.Integer(area.To.Y);
		writer.Integer(area.Radius);
		writer.Integer(std::int64_t(area.Units.size()));
		for (auto const & [id, house] : area.Units) {
			writer.Integer(id);
			writer.Integer(house);
		}
	}
}


void RuntimeClass::ImplClass::Load_Watches(ReaderClass & reader, WatchesType & watches) const
{
	std::int64_t const houses = reader.Integer(0, INT_MAX);
	for (std::int64_t index = 0; index < houses && reader.Is_Valid(); index++) {
		watches.LowPower.insert(int(reader.Integer(INT_MIN, INT_MAX)));
	}
	std::int64_t const areas = reader.Integer(0, INT_MAX);
	for (std::int64_t index = 0; index < areas && reader.Is_Valid(); index++) {
		int const script = int(reader.Integer(0, std::int64_t(Scripts.size()) - 1));
		std::string const name = reader.Text();
		if (name.size() > MAX_AREA_NAME) {
			reader.Fail();
		}
		AreaType area;
		area.From.X = int(reader.Integer(INT_MIN, INT_MAX));
		area.From.Y = int(reader.Integer(INT_MIN, INT_MAX));
		area.To.X = int(reader.Integer(INT_MIN, INT_MAX));
		area.To.Y = int(reader.Integer(INT_MIN, INT_MAX));
		area.Radius = int(reader.Integer(-1, MAX_RADIUS));
		std::int64_t const units = reader.Integer(0, INT_MAX);
		for (std::int64_t entry = 0; entry < units && reader.Is_Valid(); entry++) {
			int const id = int(reader.Integer(INT_MIN, INT_MAX));
			area.Units.emplace(id, int(reader.Integer(INT_MIN, INT_MAX)));
		}
		watches.Areas.emplace(AreaKey(script, name), std::move(area));
	}
}


void RuntimeClass::ImplClass::Describe_Watches(std::vector<std::string> & lines) const
{
	for (auto const & [key, area] : Areas) {
		std::string line = Scripts[key.first].Name + " area " + key.second + " units";
		for (auto const & [id, house] : area.Units) {
			line += " " + std::to_string(id);
		}
		lines.push_back(std::move(line));
	}
}

}
