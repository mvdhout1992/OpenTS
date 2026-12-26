/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for map cells.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "building.h"
#include "cell.h"
#include "conquer.h"
#include "globals.h"
#include "mouse.h"
#include "overlay.h"
#include "scenario.h"
#include "techno.h"
#include "tiberium.h"

#include "overlay.hh"
#include "speed.hh"

#include <algorithm>

namespace LuaApi
{

namespace {

constexpr int RANDOM_CELL_TRIES = 100;


int Cell_Land(lua_State * lua)
{
	lua_pushstring(lua, Name_From_Land(Map[Check_Cell(lua, 1)].Land_Type()));
	return(1);
}


int Cell_Building(lua_State * lua)
{
	Push_Techno(lua, Map[Check_Cell(lua, 1)].Cell_Building());
	return(1);
}


int Cell_Unit(lua_State * lua)
{
	CellClass const & cell = Map[Check_Cell(lua, 1)];
	TechnoClass const * const building = cell.Cell_Building();
	TechnoClass const * unit = cell.Cell_Techno(Point2D(0, 0), false, building);
	if (unit == nullptr) {
		unit = cell.Cell_Techno(Point2D(0, 0), true, building);
	}
	Push_Techno(lua, unit);
	return(1);
}


int Cell_Tiberium_Value(lua_State * lua)
{
	lua_pushinteger(lua, Map[Check_Cell(lua, 1)].Tiberium_Value());
	return(1);
}


int Tiberium_Amount(CellClass const & cell)
{
	return(Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE ? cell.OverlayData + 1 : 0);
}


int Cell_Place_Tiberium(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 2);
	int const amount = Script::Check_Int(lua, 3);
	Cell const cell = Check_Cell(lua, 1);
	TiberiumType type = TIBERIUM_NONE;
	for (int index = 0; index < Tiberiums.Count(); index++) {
		if (stricmp(Tiberiums[index]->Name(), name.c_str()) == 0) {
			type = TiberiumType(index);
		}
	}
	if (type == TIBERIUM_NONE) {
		return(luaL_error(lua, "the rules have no Tiberium named '%s'", name.c_str()));
	}
	luaL_argcheck(lua, amount >= 1 && amount <= Tiberiums[type]->FrameCount, 3, "the amount is above what one cell holds");

	Begin_Change(lua, "place_tiberium", amount, name + " " + Script::Cell_Text(Script::CellType{cell.X, cell.Y}));

	// The engine adds the number to Tiberium that is there, but starts a new field one higher.
	CellClass & place = Map[cell];
	int const data = Tiberium_Amount(place) > 0 ? std::min(amount, Tiberiums[type]->FrameCount - 1) : amount - 1;
	return(Push_Result(lua, place.Place_Tiberium(type, data)));
}


// Returns the amount that was removed.
int Cell_Reduce_Tiberium(lua_State * lua)
{
	int const amount = Script::Check_Int(lua, 2);
	luaL_argcheck(lua, amount >= 1, 2, "the amount must be at least 1");
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "reduce_tiberium", amount, cell);

	// A Tiberium tree counts as Tiberium in the engine, even in a cell without any.
	CellClass & place = Map[cell];
	int const before = Tiberium_Amount(place);
	if (before > 0) {
		place.Reduce_Tiberium(amount);
	}
	lua_pushinteger(lua, before - Tiberium_Amount(place));
	return(1);
}


int Cell_Is_Buildable(lua_State * lua)
{
	return(Push_Result(lua, Map[Check_Cell(lua, 1)].Is_Clear_To_Build()));
}


// ---- world ----

// Accepts two numbers, or a cell that was kept in state.
int World_Cell(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::CellType cell;
	if (lua_isnumber(lua, 1)) {
		cell = Script::CellType{Script::Check_Int(lua, 1), Script::Check_Int(lua, 2)};
	} else {
		cell = Script::Check_Cell(lua, 1);
	}
	if (Is_On_Map(cell)) {
		Script::Push_Cell(lua, cell);
	} else {
		lua_pushnil(lua);
	}
	return(1);
}


int World_Waypoint(lua_State * lua)
{
	Script::Check_Running(lua);
	WAYPOINT const waypoint = Script::Check_Int(lua, 1);
	if (Scen->Is_Valid_Waypoint(waypoint)) {
		Push_Cell(lua, Scen->Get_Waypoint_Cell(waypoint));
	} else {
		lua_pushnil(lua);
	}
	return(1);
}


int World_Free_Cell(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Script::Charge(lua, 500);
	Push_Cell(lua, Map.Nearby_Location(cell, SPEED_FOOT));
	return(1);
}


// Returns nil when no try lands on the map, because the engine picks from a larger rectangle.
int World_Random_Cell(lua_State * lua)
{
	Begin_Change(lua, "random_cell");
	for (int tries = 0; tries < RANDOM_CELL_TRIES; tries++) {
		Cell const cell = Map.Pick_Random_Location();
		if (Is_On_Map(Script::CellType{cell.X, cell.Y})) {
			Push_Cell(lua, cell);
			return(1);
		}
	}
	lua_pushnil(lua);
	return(1);
}


int World_Place_Crate(lua_State * lua)
{
	Begin_Change(lua, "place_crate");
	return(Push_Result(lua, Map.Place_Random_Crate()));
}


constexpr luaL_Reg CELL_METHODS[] = {
	{"building", Cell_Building},
	{"is_buildable", Cell_Is_Buildable},
	{"land", Cell_Land},
	{"place_tiberium", Cell_Place_Tiberium},
	{"reduce_tiberium", Cell_Reduce_Tiberium},
	{"tiberium_value", Cell_Tiberium_Value},
	{"unit", Cell_Unit},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"cell", World_Cell},
	{"free_cell", World_Free_Cell},
	{"place_crate", World_Place_Crate},
	{"random_cell", World_Random_Cell},
	{"waypoint", World_Waypoint},
	{nullptr, nullptr},
};

}


void Add_Cell_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::CELL_TYPE, CELL_METHODS);
}


void Add_Cell_Functions(lua_State * lua)
{
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
}

}
