/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The argument checks and results that the script functions share.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "building.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "mouse.h"
#include "target.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"

#include <climits>

namespace LuaApi
{

TechnoClass * Find_Object(int id)
{
	if (!TargetTracker.Is_Present(id)) {
		return(nullptr);
	}
	AbstractClass * const abstract = TargetTracker[id];
	if (abstract == nullptr || !abstract->Is_Techno()) {
		return(nullptr);
	}

	// A dead object stays in the tracker until the end of the frame.
	TechnoClass * const techno = static_cast<TechnoClass *>(abstract);
	return(techno->IsActive && techno->Strength > 0 ? techno : nullptr);
}


HouseClass * Find_House(int id)
{
	return(id >= 0 && id < Houses.Count() ? Houses[id] : nullptr);
}


TechnoTypeClass const * Find_Type(char const * name)
{
	for (int index = 0; index < TechnoTypes.Count(); index++) {
		if (TechnoTypes[index] != nullptr && stricmp(TechnoTypes[index]->Name(), name) == 0) {
			return(TechnoTypes[index]);
		}
	}
	return(nullptr);
}


bool Is_On_Map(Script::CellType cell)
{
	return(cell.X >= 0 && cell.Y >= 0 && cell.X <= SHRT_MAX && cell.Y <= SHRT_MAX && Map.In_Radar(Cell(cell.X, cell.Y)));
}


HouseClass * Check_House(lua_State * lua, int index)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5);
	int const id = Script::Handle_ID(lua, index, Script::HOUSE_TYPE);
	HouseClass * const house = Find_House(id);
	if (house == nullptr) {
		luaL_error(lua, "house %d no longer exists", id);
	}
	return(house);
}


TechnoClass * Check_Techno(lua_State * lua, int index)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5);
	int const id = Script::Handle_ID(lua, index, Script::OBJECT_TYPE);
	TechnoClass * const techno = Find_Object(id);
	if (techno == nullptr) {
		luaL_error(lua, "object %d no longer exists; check :is_valid() first", id);
	}
	return(techno);
}


FootClass * Check_Foot(lua_State * lua, int index)
{
	TechnoClass * const techno = Check_Techno(lua, index);
	if (!techno->Is_Foot()) {
		luaL_error(lua, "object %d is a building, so it can't move", techno->Fetch_ID());
	}
	return(static_cast<FootClass *>(techno));
}


BuildingClass * Check_Building(lua_State * lua, int index)
{
	TechnoClass * const techno = Check_Techno(lua, index);
	if (techno->RTTI != RTTI_BUILDING) {
		luaL_error(lua, "object %d is not a building", techno->Fetch_ID());
	}
	return(static_cast<BuildingClass *>(techno));
}


Cell Check_Cell(lua_State * lua, int index)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5);
	Script::CellType const cell = Script::Check_Cell(lua, index);
	if (!Is_On_Map(cell)) {
		luaL_error(lua, "cell %d,%d is not on the map", cell.X, cell.Y);
	}
	return(Cell(cell.X, cell.Y));
}


TechnoTypeClass const * Check_Type(lua_State * lua, int index)
{
	TechnoTypeClass const * type = nullptr;
	if (lua_type(lua, index) == LUA_TSTRING) {
		Script::Charge(lua, 20 + TechnoTypes.Count() / 8);
		type = Find_Type(lua_tostring(lua, index));
		if (type == nullptr) {
			luaL_error(lua, "the rules have no type named '%s'", lua_tostring(lua, index));
		}
	} else {
		Script::Charge(lua, 5);
		int const id = Script::Handle_ID(lua, index, TYPE_TYPE);
		if (id < 0 || id >= TechnoTypes.Count() || TechnoTypes[id] == nullptr) {
			luaL_error(lua, "type %d no longer exists", id);
		}
		type = TechnoTypes[id];
	}
	return(type);
}


int Check_Range(lua_State * lua, int index, int low, int high)
{
	int const value = Script::Check_Int(lua, index);
	if (value < low || value > high) {
		luaL_error(lua, "%d is out of range; use %d to %d", value, low, high);
	}
	return(value);
}


TeamTypeClass * Check_Team_Type(lua_State * lua, char const * name)
{
	TeamTypeClass * const type = TeamTypeClass::From_Name(name);
	if (type == nullptr) {
		luaL_error(lua, "there is no team type named '%s'", name);
	}

	// The engine reads both without checking them.
	if (type->TaskForce == nullptr || type->Script == nullptr) {
		luaL_error(lua, "team type '%s' has no task force or no script", name);
	}
	return(type);
}


void Push_House(lua_State * lua, HouseClass const * house)
{
	if (house == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, Script::HOUSE_TYPE, house->HeapID);
	}
}


void Push_Techno(lua_State * lua, TechnoClass const * techno)
{
	if (techno == nullptr || Find_Object(techno->Fetch_ID()) == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, Script::OBJECT_TYPE, techno->Fetch_ID());
	}
}


void Push_Cell(lua_State * lua, Cell const & cell)
{
	Script::CellType const value{cell.X, cell.Y};
	if (Is_On_Map(value)) {
		Script::Push_Cell(lua, value);
	} else {
		lua_pushnil(lua);
	}
}


void Push_Target(lua_State * lua, AbstractClass const * target)
{
	if (target != nullptr && target->Is_Techno()) {
		Push_Techno(lua, static_cast<TechnoClass const *>(target));
	} else if (target != nullptr && target->RTTI == RTTI_CELL) {
		Push_Cell(lua, static_cast<CellClass const *>(target)->CellID);
	} else {
		lua_pushnil(lua);
	}
}


void Push_Type(lua_State * lua, TechnoTypeClass const * type)
{
	for (int index = 0; index < TechnoTypes.Count() && type != nullptr; index++) {
		if (TechnoTypes[index] == type) {
			Script::Push_Handle(lua, TYPE_TYPE, index);
			return;
		}
	}
	lua_pushnil(lua);
}


int Push_Percent(lua_State * lua, double bias)
{
	lua_pushinteger(lua, int(bias * 100.0 + 0.5));
	return(1);
}


int Push_Result(lua_State * lua, bool result)
{
	lua_pushboolean(lua, result);
	return(1);
}


void Begin_Change(lua_State * lua, char const * name, std::initializer_list<int> values)
{
	std::string text = name;
	for (int const value : values) {
		text += " " + std::to_string(value);
	}
	Script::Begin_Change(lua, text);
}


void Begin_Change(lua_State * lua, char const * name, int id, Cell const & cell)
{
	Begin_Change(lua, name, id, Script::Cell_Text(Script::CellType{cell.X, cell.Y}));
}


void Begin_Change(lua_State * lua, char const * name, int id, std::string const & text)
{
	Script::Begin_Change(lua, std::string(name) + " " + std::to_string(id) + " " + text);
}


void Add_To_Global(lua_State * lua, char const * name, luaL_Reg const * functions)
{
	lua_getfield(lua, -1, name);
	luaL_setfuncs(lua, functions, 0);
	lua_pop(lua, 1);
}

}
