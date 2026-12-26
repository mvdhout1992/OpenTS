/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for units, and those that units share with buildings.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "mouse.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"

#include "move.hh"
#include "radio.hh"

namespace LuaApi
{

namespace {

int Unit_Kind(lua_State * lua)
{
	switch (Check_Techno(lua, 1)->RTTI) {
		case RTTI_BUILDING: lua_pushliteral(lua, "building"); break;
		case RTTI_INFANTRY: lua_pushliteral(lua, "infantry"); break;
		case RTTI_UNIT:     lua_pushliteral(lua, "vehicle"); break;
		case RTTI_AIRCRAFT: lua_pushliteral(lua, "aircraft"); break;
		default:            lua_pushnil(lua); break;
	}
	return(1);
}


int Unit_Max_Health(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->Class_Of()->MaxStrength);
	return(1);
}


int Unit_Rank(lua_State * lua)
{
	switch (Check_Techno(lua, 1)->Veterancy.Get_Rank()) {
		case RANK_VETERAN: lua_pushliteral(lua, "veteran"); break;
		case RANK_ELITE:   lua_pushliteral(lua, "elite"); break;
		default:           lua_pushliteral(lua, "rookie"); break;
	}
	return(1);
}


int Unit_Set_Rank(lua_State * lua)
{
	static constexpr char const * NAMES[] = {"rookie", "veteran", "elite", nullptr};
	int const rank = luaL_checkoption(lua, 2, nullptr, NAMES);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_rank", {techno->Fetch_ID(), rank});
	switch (rank) {
		case 1:  techno->Veterancy.Set_Veteran(); break;
		case 2:  techno->Veterancy.Set_Elite(); break;
		default: techno->Veterancy.Set_Rookie(); break;
	}
	return(0);
}


void Leave_Team(FootClass & foot)
{
	if (foot.Team != nullptr) {
		foot.Team->Remove(&foot);
	}
}


int Unit_Set_Owner(lua_State * lua)
{
	TechnoClass * const techno = Check_Techno(lua, 1);
	HouseClass * const house = Check_House(lua, 2);
	Begin_Change(lua, "set_owner", {techno->Fetch_ID(), house->HeapID});
	if (house->IsObserver || house->IsDefeated || techno->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	int const id = techno->Fetch_ID();
	if (house != techno->House) {
		if (techno->Is_Foot()) {
			Leave_Team(static_cast<FootClass &>(*techno));
		}
		techno->Captured(house);
	}

	// A map trigger that waits for the capture can destroy the object.
	TechnoClass const * const captured = Find_Object(id);
	return(Push_Result(lua, captured != nullptr && captured->House == house));
}


int Unit_Set_Armor(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 1, 10000);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_armor", {techno->Fetch_ID(), percent});
	techno->ArmorBias = percent / 100.0;
	return(0);
}


int Unit_Set_Firepower(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 0, 10000);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_firepower", {techno->Fetch_ID(), percent});
	techno->FirepowerBias = percent / 100.0;
	return(0);
}


int Unit_Set_Speed(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 1, 1000);
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "set_speed", {foot->Fetch_ID(), percent});
	foot->SpeedBias = percent / 100.0;
	return(0);
}


// Returns nil for a type with unlimited ammunition.
int Unit_Ammo(lua_State * lua)
{
	TechnoClass const * const techno = Check_Techno(lua, 1);
	if (techno->TClass->MaxAmmo < 0) {
		lua_pushnil(lua);
	} else {
		lua_pushinteger(lua, techno->Ammo);
	}
	return(1);
}


int Unit_Set_Ammo(lua_State * lua)
{
	int const ammo = Script::Check_Int(lua, 2);
	TechnoClass * const techno = Check_Techno(lua, 1);
	int const most = techno->TClass->MaxAmmo;
	if (most < 0) {
		return(luaL_error(lua, "%s has unlimited ammunition", techno->TClass->Name()));
	}
	luaL_argcheck(lua, ammo >= 0 && ammo <= most, 2, "ammunition must be 0 to the type's maximum");
	Begin_Change(lua, "set_ammo", {techno->Fetch_ID(), ammo});
	techno->Ammo = ammo;
	techno->Mark(MARK_CHANGE);
	return(0);
}


// Without IsCloakable, a type that can't cloak would uncloak again in the next frame.
int Unit_Cloak(lua_State * lua)
{
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "cloak", {techno->Fetch_ID()});
	if (techno->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	techno->IsCloakable = true;
	techno->Do_Cloak();
	return(Push_Result(lua, true));
}


int Unit_Uncloak(lua_State * lua)
{
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "uncloak", {techno->Fetch_ID()});
	if (techno->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	techno->IsCloakable = techno->TClass->IsCloakable;
	techno->Do_Uncloak();
	return(Push_Result(lua, true));
}


int Unit_Add_Waypoint(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "add_waypoint", foot->Fetch_ID(), cell);
	if (foot->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	foot->Queue_Navigation_List(&Map[cell]);
	return(Push_Result(lua, true));
}


int Unit_Teleport(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	FootClass * const foot = Check_Foot(lua, 1);
	int const id = foot->Fetch_ID();
	if (foot->RTTI == RTTI_AIRCRAFT) {
		return(luaL_error(lua, "object %d is an aircraft, and only infantry and vehicles can teleport", id));
	}
	Begin_Change(lua, "teleport", id, cell);

	// A tethered unit is still inside a factory or a refinery.
	if (foot->IsInLimbo || foot->IsTethered || foot->In_Which_Layer() != LAYER_GROUND
			|| foot->Can_Enter_Cell(&Map[cell], FACING_NONE, -1, nullptr, false) != MOVE_OK) {
		return(Push_Result(lua, false));
	}

	if (foot->In_Radio_Contact()) {
		foot->Transmit_Message(RADIO_OVER_OUT);
	}
	foot->Clear_Navigation_List();
	foot->Assign_Target(nullptr);
	foot->Assign_Destination(nullptr);

	Coord const old = foot->Get_Coord();
	Dir256 const facing = foot->PrimaryFacing.Current().As_Dir256();
	if (!foot->Limbo()) {
		return(Push_Result(lua, false));
	}
	if (foot->Unlimbo(Map[cell].Cell_Coord(), facing)) {
		return(Push_Result(lua, true));
	}

	ScenarioInit++;
	bool const isback = foot->Unlimbo(old, facing);
	ScenarioInit--;
	if (!isback) {
		// Left off the map, it would keep its house from ever being defeated.
		delete foot;
		return(luaL_error(lua, "object %d fits neither the new cell nor its old one, so it was removed", id));
	}
	return(Push_Result(lua, false));
}


constexpr luaL_Reg METHODS[] = {
	{"add_waypoint", Unit_Add_Waypoint},
	{"ammo", Unit_Ammo},
	{"cloak", Unit_Cloak},
	{"kind", Unit_Kind},
	{"max_health", Unit_Max_Health},
	{"rank", Unit_Rank},
	{"set_ammo", Unit_Set_Ammo},
	{"set_armor", Unit_Set_Armor},
	{"set_firepower", Unit_Set_Firepower},
	{"set_owner", Unit_Set_Owner},
	{"set_rank", Unit_Set_Rank},
	{"set_speed", Unit_Set_Speed},
	{"teleport", Unit_Teleport},
	{"uncloak", Unit_Uncloak},
	{nullptr, nullptr},
};

}


void Add_Unit_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::OBJECT_TYPE, METHODS);
}

}
