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
#include "builtype.h"
#include "cell.h"
#include "conquer.h"
#include "globals.h"
#include "house.h"
#include "isotype.h"
#include "mouse.h"
#include "overlay.h"
#include "overtype.h"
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


int Cell_Height(lua_State * lua)
{
	lua_pushinteger(lua, Map[Check_Cell(lua, 1)].Height);
	return(1);
}


int Cell_Has_Bridge(lua_State * lua)
{
	return(Push_Result(lua, Map[Check_Cell(lua, 1)].Is_Bridge_Here()));
}


int Cell_Has_Tunnel(lua_State * lua)
{
	return(Push_Result(lua, Map[Check_Cell(lua, 1)].Has_Tunnel()));
}


int Cell_Is_Shrouded(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	return(Push_Result(lua, Map.Is_Shrouded(Map[cell].Cell_Coord(), Check_House(lua, 2))));
}


int Cell_Is_Fogged(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	return(Push_Result(lua, Map.Is_Fogged(Map[cell].Cell_Coord(), Check_House(lua, 2))));
}


bool Has_Wall(CellClass const & cell)
{
	return(cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall);
}


int Cell_Has_Wall(lua_State * lua)
{
	return(Push_Result(lua, Has_Wall(Map[Check_Cell(lua, 1)])));
}


int Cell_Destroy_Wall(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "destroy_wall", 0, cell);
	bool const iswall = Has_Wall(Map[cell]);
	if (iswall) {
		Map[cell].Reduce_Wall(-1);
	}
	return(Push_Result(lua, iswall));
}


// One call can damage a section without breaking it.
int Cell_Damage_Bridge(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "damage_bridge", 0, cell);
	return(Push_Result(lua, Map.Damage_Bridge(cell)));
}


int Cell_Repair_Bridge(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "repair_bridge", 0, cell);
	bool const isbroken = Map.Can_Repair_Bridge(cell);
	if (isbroken) {
		bool istrain = false;
		for (int y = -2; y <= 2; y++) {
			for (int x = -2; x <= 2; x++) {
				IsometricTileType const tile = Map[Cell(cell.X + x, cell.Y + y)].ITType;
				istrain = istrain || (tile >= IsometricTileTypeClass::TrainBridgeSet && tile < IsometricTileTypeClass::TrainBridgeSet + TRAIN_BRIDGE_COUNT);
			}
		}
		if (istrain) {
			Map.Repair_Train_Bridge(cell);
		} else {
			Map.Repair_Bridge(cell);
		}
	}
	return(Push_Result(lua, isbroken));
}


// The first call cracks the ice, and the next one breaks it.
int Cell_Crack_Ice(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "crack_ice", 0, cell);
	return(Push_Result(lua, Map.Crack_Ice(&Map[cell], nullptr)));
}


// ---- world ----

// Tells if a normal ground unit could drive between the cells.
int World_Is_Connected(lua_State * lua)
{
	Cell const from = Check_Cell(lua, 1);
	Cell const to = Check_Cell(lua, 2);
	Script::Charge(lua, 20);
	return(Push_Result(lua, Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL)));
}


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
	if (lua_isnoneornil(lua, 1)) {
		Begin_Change(lua, "place_crate");
		return(Push_Result(lua, Map.Place_Random_Crate()));
	}
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "place_crate", 0, cell);
	return(Push_Result(lua, Map.Place_Crate(cell)));
}


// The wall, crate, Tiberium or other thing that lies on the cell.
int Cell_Overlay(lua_State * lua)
{
	int const overlay = Map[Check_Cell(lua, 1)].Overlay;
	if (overlay < 0 || overlay >= OverlayTypes.Count()) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, OverlayTypes[overlay]->Name());
	}
	return(1);
}


int Cell_Place_Wall(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	Cell const cell = Check_Cell(lua, 1);
	HouseClass * const house = Check_House(lua, 3);
	BuildingTypeClass * const wall = type->Fetch_RTTI() == RTTI_BUILDINGTYPE ? BuildingTypes[type->Fetch_Heap_ID()] : nullptr;
	if (wall == nullptr || !wall->IsWall || wall->ToOverlay == nullptr) {
		return(luaL_error(lua, "%s is not a wall", type->Name()));
	}
	Begin_Change(lua, "place_wall", house->HeapID, cell);
	if (!Map[cell].Is_Clear_To_Build(wall->Speed, wall, house)) {
		return(Push_Result(lua, false));
	}
	ObjectClass * const object = wall->Create_One_Of(house);
	if (object == nullptr) {
		return(Push_Result(lua, false));
	}
	if (!object->Unlimbo(Coord(cell)) && object->IsActive) {
		delete object;
	}
	return(Push_Result(lua, Has_Wall(Map[cell])));
}


constexpr luaL_Reg CELL_METHODS[] = {
	{"building", Cell_Building},
	{"crack_ice", Cell_Crack_Ice},
	{"damage_bridge", Cell_Damage_Bridge},
	{"destroy_wall", Cell_Destroy_Wall},
	{"has_bridge", Cell_Has_Bridge},
	{"has_tunnel", Cell_Has_Tunnel},
	{"has_wall", Cell_Has_Wall},
	{"height", Cell_Height},
	{"is_buildable", Cell_Is_Buildable},
	{"is_fogged", Cell_Is_Fogged},
	{"is_shrouded", Cell_Is_Shrouded},
	{"land", Cell_Land},
	{"overlay", Cell_Overlay},
	{"place_tiberium", Cell_Place_Tiberium},
	{"place_wall", Cell_Place_Wall},
	{"reduce_tiberium", Cell_Reduce_Tiberium},
	{"repair_bridge", Cell_Repair_Bridge},
	{"tiberium_value", Cell_Tiberium_Value},
	{"unit", Cell_Unit},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"cell", World_Cell},
	{"free_cell", World_Free_Cell},
	{"is_connected", World_Is_Connected},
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
