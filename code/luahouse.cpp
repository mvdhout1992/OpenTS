/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The house functions of the script API.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "mouse.h"
#include "scenario.h"
#include "techno.h"
#include "techtype.h"

namespace LuaApi
{

namespace {

bool Is_Playing(HouseClass const & house)
{
	return(!house.IsDefeated && !house.IsObserver && !house.Class->IsMultiplayPassive);
}


HouseClass * Check_Other(lua_State * lua, HouseClass const * house)
{
	HouseClass * const other = Check_House(lua, 2);
	luaL_argcheck(lua, other != house, 2, "a house has no alliance with itself");
	return(other);
}


int House_Power_Output(lua_State * lua)
{
	lua_pushinteger(lua, Check_House(lua, 1)->Power_Output());
	return(1);
}


int House_Power_Drain(lua_State * lua)
{
	lua_pushinteger(lua, Check_House(lua, 1)->Power_Drain());
	return(1);
}


int House_Score(lua_State * lua)
{
	lua_pushinteger(lua, Check_House(lua, 1)->PointTotal);
	return(1);
}


// The base's center needs a building, so a house without one uses its start position.
int House_Base_Cell(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	Cell cell = house->Center.As_Cell();
	if (house->Center == COORD_NONE || !Is_On_Map(Script::CellType{cell.X, cell.Y})) {
		cell = Scen->Is_Valid_Waypoint(house->SpawnWaypoint) ? Scen->Get_Waypoint_Cell(house->SpawnWaypoint) : CELL_NONE;
	}
	for (int index = 0; index < Technos.Count() && cell == CELL_NONE; index++) {
		TechnoClass const * const techno = Technos[index];
		if (techno->House == house && techno->IsActive && !techno->IsInLimbo) {
			cell = techno->Get_Coord().As_Cell();
		}
	}
	Push_Cell(lua, cell);
	return(1);
}


int House_Is_Ally(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	HouseClass const * const other = Check_House(lua, 2);
	return(Push_Result(lua, house->Is_Ally(other)));
}


// Changes nothing when either side can't join, so an alliance is never one-sided.
int House_Make_Ally(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	HouseClass * const other = Check_Other(lua, house);
	Begin_Change(lua, "make_ally", {house->HeapID, other->HeapID});
	if ((house->Is_Ally(other) || house->Is_Allowed_To_Ally(other)) && (other->Is_Ally(house) || other->Is_Allowed_To_Ally(house))) {
		house->Make_Ally(other);
		other->Make_Ally(house);
	}
	return(Push_Result(lua, house->Is_Ally(other) && other->Is_Ally(house)));
}


int House_Make_Enemy(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	HouseClass * const other = Check_Other(lua, house);
	Begin_Change(lua, "make_enemy", {house->HeapID, other->HeapID});
	house->Make_Enemy(other);
	return(Push_Result(lua, !house->Is_Ally(other)));
}


// Passengers count. Objects still in production do not.
int House_Count(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	Script::Charge(lua, Technos.Count() / 4);
	int count = 0;
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * const techno = Technos[index];
		if (techno->House == house && techno->TClass == type && techno->IsActive && techno->Strength > 0 && techno->HasEnteredPlay) {
			count++;
		}
	}
	lua_pushinteger(lua, count);
	return(1);
}


// The same calls that the map's "destroy all" trigger action makes.
void Defeat(HouseClass & house)
{
	house.Blowup_All();
	house.MPlayer_Defeated();
}


int House_Defeat(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "defeat", {house->HeapID});
	bool const isplaying = Is_Playing(*house);
	if (isplaying) {
		Defeat(*house);
	}
	return(Push_Result(lua, isplaying));
}


// The game ends only when the houses left are allied both ways, so a one-sided ally loses too.
int House_Win(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "win", {house->HeapID});
	bool const isplaying = Is_Playing(*house);
	for (int index = 0; index < Houses.Count() && isplaying; index++) {
		HouseClass * const other = Houses[index];
		if (other != nullptr && other != house && Is_Playing(*other) && (!house->Is_Ally(other) || !other->Is_Ally(house))) {
			Defeat(*other);
		}
	}
	return(Push_Result(lua, isplaying));
}


int House_Reveal_Map(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "reveal_map", {house->HeapID});
	Map.Reveal_The_Map(house, false);
	return(0);
}


constexpr luaL_Reg METHODS[] = {
	{"base_cell", House_Base_Cell},
	{"count", House_Count},
	{"defeat", House_Defeat},
	{"is_ally", House_Is_Ally},
	{"make_ally", House_Make_Ally},
	{"make_enemy", House_Make_Enemy},
	{"power_drain", House_Power_Drain},
	{"power_output", House_Power_Output},
	{"reveal_map", House_Reveal_Map},
	{"score", House_Score},
	{"win", House_Win},
	{nullptr, nullptr},
};

}


void Add_House_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::HOUSE_TYPE, METHODS);
}

}
