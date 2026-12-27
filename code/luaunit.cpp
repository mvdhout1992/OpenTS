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
#include "aircraft.h"
#include "ambient.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "mission.h"
#include "modscript.h"
#include "mouse.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "tiberium.h"
#include "unit.h"
#include "voc.h"

#include "mission.hh"
#include "move.hh"
#include "radio.hh"

#include <utility>
#include <vector>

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


int Unit_Mission(lua_State * lua)
{
	lua_pushstring(lua, MissionClass::Mission_Name(Check_Techno(lua, 1)->Get_Mission()));
	return(1);
}


int Unit_Target(lua_State * lua)
{
	Push_Target(lua, Check_Techno(lua, 1)->TarCom);
	return(1);
}


int Unit_Destination(lua_State * lua)
{
	Push_Target(lua, Check_Foot(lua, 1)->NavCom);
	return(1);
}


// Returns 0 to 7, clockwise from north.
int Unit_Facing(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->PrimaryFacing.Current().As_Dir8());
	return(1);
}


int Unit_Armor(lua_State * lua)
{
	return(Push_Percent(lua, Check_Techno(lua, 1)->ArmorBias));
}


int Unit_Firepower(lua_State * lua)
{
	return(Push_Percent(lua, Check_Techno(lua, 1)->FirepowerBias));
}


int Unit_Speed(lua_State * lua)
{
	return(Push_Percent(lua, Check_Foot(lua, 1)->SpeedBias));
}


int Unit_Sensor_Radius(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->Sensor_Radius());
	return(1);
}


int Unit_Group(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->Group);
	return(1);
}


int Unit_Set_Group(lua_State * lua)
{
	int const group = Script::Check_Int(lua, 2);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_group", {techno->Fetch_ID(), group});
	techno->Group = group;
	return(0);
}


int Unit_In_Team(lua_State * lua)
{
	return(Push_Result(lua, Check_Foot(lua, 1)->Team != nullptr));
}


int Unit_Is_Harvesting(lua_State * lua)
{
	TechnoClass const * const techno = Check_Techno(lua, 1);
	return(Push_Result(lua, techno->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(techno)->IsHarvesting));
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


// Switches the object off for a time, as an EMP blast does.
int Unit_Flash(lua_State * lua)
{
	int const frames = Check_Range(lua, 2, 0, 10000);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "flash", {techno->Fetch_ID(), frames});
	techno->FlashCount = frames;
	return(Push_Result(lua, !techno->IsInLimbo));
}


// The height above the ground or bridge, in levels of the map.
int Unit_Altitude(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->HeightAGL / LEVEL_LEPTON_H);
	return(1);
}


int Unit_In_Air(lua_State * lua)
{
	TechnoClass const * const techno = Check_Techno(lua, 1);
	LayerType const layer = techno->In_Which_Layer();
	return(Push_Result(lua, !techno->IsInLimbo && (layer == LAYER_AIR || layer == LAYER_TOP)));
}


// The distance in cells to another object or to a cell.
int Unit_Distance(lua_State * lua)
{
	Coord goal;
	if (luaL_testudata(lua, 2, Script::OBJECT_TYPE) != nullptr) {
		goal = Check_Techno(lua, 2)->Center_Coord();
	} else {
		goal = Map[Check_Cell(lua, 2)].Center_Coord();
	}
	lua_pushinteger(lua, Check_Techno(lua, 1)->Distance(goal) / CELL_LEPTON);
	return(1);
}


int Unit_Fear(lua_State * lua)
{
	TechnoClass const * const techno = Check_Techno(lua, 1);
	if (techno->RTTI == RTTI_INFANTRY) {
		lua_pushinteger(lua, static_cast<InfantryClass const *>(techno)->Fear);
	} else {
		lua_pushnil(lua);
	}
	return(1);
}


int Unit_Set_Fear(lua_State * lua)
{
	int const fear = Check_Range(lua, 2, FEAR_NONE, FEAR_MAXIMUM);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_fear", {techno->Fetch_ID(), fear});
	if (techno->RTTI != RTTI_INFANTRY) {
		return(Push_Result(lua, false));
	}
	static_cast<InfantryClass *>(techno)->Fear = FearType(fear);
	return(Push_Result(lua, true));
}


int Unit_Is_Prone(lua_State * lua)
{
	TechnoClass const * const techno = Check_Techno(lua, 1);
	return(Push_Result(lua, techno->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(techno)->IsProne));
}


int Unit_Is_Moving(lua_State * lua)
{
	FootClass const * const foot = Check_Foot(lua, 1);
	return(Push_Result(lua, !foot->IsInLimbo && foot->Locomotion != nullptr && foot->Locomotion->Is_Moving()));
}


int Unit_Crash(lua_State * lua)
{
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "crash", {techno->Fetch_ID()});
	return(Push_Result(lua, techno->RTTI == RTTI_AIRCRAFT && !techno->IsInLimbo && static_cast<AircraftClass *>(techno)->Crash(nullptr)));
}


// Drops one passenger from an aircraft in flight.
int Unit_Paradrop(lua_State * lua)
{
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "paradrop", {techno->Fetch_ID()});
	int const count = techno->Cargo.How_Many();
	if (techno->RTTI != RTTI_AIRCRAFT || techno->IsInLimbo || count == 0 || techno->HeightAGL < LEVEL_LEPTON_H
			|| techno->Cargo.Attached_Object()->RTTI != RTTI_INFANTRY) {
		return(Push_Result(lua, false));
	}
	static_cast<AircraftClass *>(techno)->Paradrop_Cargo();
	return(Push_Result(lua, techno->Cargo.How_Many() < count));
}


// The Tiberium on board or in the building, by name.
int Unit_Tiberium(lua_State * lua)
{
	StorageClass const & storage = Check_Techno(lua, 1)->Storage;
	lua_newtable(lua);
	for (int index = 0; index < Tiberiums.Count(); index++) {
		int const amount = storage.Get_Amount(index);
		if (amount > 0) {
			lua_pushinteger(lua, amount);
			lua_setfield(lua, -2, Tiberiums[index]->Name());
		}
	}
	return(1);
}


int Unit_Tiberium_Value(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->Storage.Get_Total_Value());
	return(1);
}


// A building's Tiberium belongs to the house's own total, so only units can be emptied.
int Unit_Empty_Tiberium(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "empty_tiberium", {foot->Fetch_ID()});
	int const amount = foot->Storage.Get_Total_Amount();
	for (int slot = foot->Storage.First_Used_Slot(); slot != -1; slot = foot->Storage.First_Used_Slot()) {
		foot->Storage.Decrease_Amount(foot->Storage.Get_Amount(slot), slot);
	}
	foot->Mark(MARK_CHANGE);
	lua_pushinteger(lua, amount);
	return(1);
}


// The building or unit that it is docked with or talks to by radio.
int Unit_Contact(lua_State * lua)
{
	Push_Techno(lua, Check_Techno(lua, 1)->Contact_With_Whom());
	return(1);
}


// 100 makes an object veteran and 200 elite.
int Unit_Experience(lua_State * lua)
{
	lua_pushinteger(lua, Check_Techno(lua, 1)->Veterancy.To_Integer());
	return(1);
}


int Unit_Set_Experience(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 0, 1000);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_experience", {techno->Fetch_ID(), percent});
	techno->Veterancy.Set_Experience(percent / 100.0);
	return(0);
}


// Every machine runs this, and each plays the sound only when its player is near enough to hear it.
int Unit_Loop_Sound(lua_State * lua)
{
	std::string const name = lua_isnoneornil(lua, 2) ? "" : luaL_checkstring(lua, 2);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "loop_sound", techno->Fetch_ID(), name);
	VocType const sound = name.empty() ? VOC_NONE : VocClass::From_Name(name.c_str());
	if (!name.empty() && sound == VOC_NONE) {
		DebugString("Lua: there is no sound named '%s'\n", name.c_str());
	}
	AmbientSounds.Attach(techno, sound);
	return(0);
}


int Unit_Stun(lua_State * lua)
{
	int const frames = Check_Range(lua, 2, 1, 100000);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "stun", {techno->Fetch_ID(), frames});
	if (techno->IsInLimbo || techno->RTTI == RTTI_AIRCRAFT) {
		return(Push_Result(lua, false));
	}
	if (techno->RTTI == RTTI_BUILDING) {
		BuildingClass * const building = static_cast<BuildingClass *>(techno);
		building->Power_Off();
		building->House->RecalcRadar = building->House->RecalcRadar || building->Class->IsRadar;
	} else {
		FootClass * const foot = static_cast<FootClass *>(techno);
		if (foot->Locomotion == nullptr) {
			return(Push_Result(lua, false));
		}
		foot->Locomotion->Power_Off();
		if (foot->Locomotion->Is_Moving()) {
			foot->Locomotion->Stop_Moving();
		}
	}
	techno->StunDuration = frames;
	return(Push_Result(lua, true));
}


// An object that is being built, sold or produced ignores orders.
bool Can_Take_Orders(TechnoClass const & techno)
{
	return(!techno.IsInLimbo && !techno.IsTethered && techno.CurrentMission != MISSION_CONSTRUCTION && techno.CurrentMission != MISSION_DECONSTRUCTION);
}


void Clear_Orders(FootClass & foot)
{
	foot.Clear_Navigation_List();
	foot.CurrentPath = PATH_NONE;
	foot.NextWaypoint = 0;
	foot.WaypointOffsetCell = Cell(0, 0);
	foot.WaypointTargetCell = Cell(0, 0);
	foot.Assign_Archive_Target(nullptr);
	foot.Transmit_Message(RADIO_OVER_OUT);
	foot.Assign_Destination(nullptr);
	foot.Assign_Target(nullptr);
}


// The same steps as a player's stop order.
int Unit_Turn(lua_State * lua)
{
	int const facing = Check_Range(lua, 2, 0, 7);
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "turn", {foot->Fetch_ID(), facing});
	if (!Can_Take_Orders(*foot) || foot->Locomotion == nullptr || foot->Locomotion->Is_Moving()) {
		return(Push_Result(lua, false));
	}
	foot->Locomotion->Do_Turn(DirType(Dir256(facing << 5)));
	return(Push_Result(lua, true));
}


int Unit_Stop(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "stop", {foot->Fetch_ID()});
	if (!Can_Take_Orders(*foot)) {
		return(Push_Result(lua, false));
	}
	Leave_Team(*foot);
	Clear_Orders(*foot);
	foot->NearbyObject = nullptr;
	if (foot->RTTI != RTTI_AIRCRAFT) {
		foot->Assign_Mission(MISSION_GUARD);
		foot->Commence();
	}
	return(Push_Result(lua, true));
}


int Unit_Clear_Route(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "clear_route", {foot->Fetch_ID()});
	foot->Clear_Navigation_List();
	return(0);
}


int Unit_Scatter(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "scatter", {foot->Fetch_ID()});
	if (!Can_Take_Orders(*foot)) {
		return(Push_Result(lua, false));
	}
	foot->IsScattering = true;
	foot->Scatter(COORD_NONE, true, false);
	return(Push_Result(lua, true));
}


bool Order_Unload(TechnoClass & techno)
{
	if (!Can_Take_Orders(techno) || !techno.Can_Deploy_Now()) {
		return(false);
	}
	techno.Transmit_Message(RADIO_OVER_OUT);
	techno.Assign_Destination(nullptr);
	techno.Assign_Target(nullptr);
	techno.Assign_Mission(MISSION_UNLOAD);
	return(true);
}


int Unit_Can_Deploy(lua_State * lua)
{
	return(Push_Result(lua, Check_Foot(lua, 1)->Can_Deploy_Now()));
}


// Returns true when the order was given. The unit may still find no room to deploy.
int Unit_Deploy(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "deploy", {foot->Fetch_ID()});
	return(Push_Result(lua, Order_Unload(*foot)));
}


// ---- Passengers ----

int Unit_Passengers(lua_State * lua)
{
	std::vector<int> ids;
	for (ObjectClass const * object = Check_Techno(lua, 1)->Cargo.Attached_Object(); object != nullptr; object = object->Next) {
		if (Find_Object(object->Fetch_ID()) != nullptr) {
			ids.push_back(object->Fetch_ID());
		}
	}
	return(Script::Push_Handles(lua, Script::OBJECT_TYPE, std::move(ids)));
}


int Unit_Load(lua_State * lua)
{
	TechnoClass * const transport = Check_Techno(lua, 1);
	FootClass * const passenger = Check_Foot(lua, 2);
	Begin_Change(lua, "load", {transport->Fetch_ID(), passenger->Fetch_ID()});
	if (transport == passenger || transport->RTTI == RTTI_BUILDING || transport->IsInLimbo || transport->IsTethered
			|| passenger->RTTI == RTTI_AIRCRAFT || !Can_Take_Orders(*passenger) || passenger->In_Which_Layer() != LAYER_GROUND
			|| !transport->House->Is_Ally(passenger->House) || transport->TClass->Max_Passengers() <= 0 || !transport->Can_Fit_Passenger(passenger)) {
		return(Push_Result(lua, false));
	}

	Leave_Team(*passenger);
	Clear_Orders(*passenger);

	// A passenger that is still flagged as on a bridge is destroyed after it gets out.
	passenger->IsOnBridge = false;
	if (!passenger->Limbo()) {
		return(Push_Result(lua, false));
	}
	transport->Cargo.Attach(passenger);
	ModScript::Entered_Transport(*passenger, *transport);
	passenger->Hidden();
	return(Push_Result(lua, true));
}


// Returns true when the order was given. Passengers get out one by one, where there is room.
int Unit_Unload(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 1);
	Begin_Change(lua, "unload", {foot->Fetch_ID()});
	return(Push_Result(lua, foot->Cargo.Is_Something_Attached() && Order_Unload(*foot)));
}


// ---- Movement ----

int Unit_Can_Reach(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	FootClass const * const foot = Check_Foot(lua, 1);
	Script::Charge(lua, 20);
	return(Push_Result(lua, !foot->IsInLimbo && Map.Is_Same_Cell_Zone(foot->Get_Coord().As_Cell(), cell, foot->TClass->MZone, foot->IsOnBridge, false)));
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
	{"altitude", Unit_Altitude},
	{"ammo", Unit_Ammo},
	{"armor", Unit_Armor},
	{"can_deploy", Unit_Can_Deploy},
	{"can_reach", Unit_Can_Reach},
	{"clear_route", Unit_Clear_Route},
	{"cloak", Unit_Cloak},
	{"contact", Unit_Contact},
	{"crash", Unit_Crash},
	{"deploy", Unit_Deploy},
	{"destination", Unit_Destination},
	{"distance", Unit_Distance},
	{"empty_tiberium", Unit_Empty_Tiberium},
	{"experience", Unit_Experience},
	{"facing", Unit_Facing},
	{"fear", Unit_Fear},
	{"firepower", Unit_Firepower},
	{"flash", Unit_Flash},
	{"group", Unit_Group},
	{"in_air", Unit_In_Air},
	{"in_team", Unit_In_Team},
	{"is_harvesting", Unit_Is_Harvesting},
	{"is_moving", Unit_Is_Moving},
	{"is_prone", Unit_Is_Prone},
	{"kind", Unit_Kind},
	{"load", Unit_Load},
	{"loop_sound", Unit_Loop_Sound},
	{"max_health", Unit_Max_Health},
	{"mission", Unit_Mission},
	{"paradrop", Unit_Paradrop},
	{"passengers", Unit_Passengers},
	{"rank", Unit_Rank},
	{"scatter", Unit_Scatter},
	{"sensor_radius", Unit_Sensor_Radius},
	{"set_ammo", Unit_Set_Ammo},
	{"set_armor", Unit_Set_Armor},
	{"set_experience", Unit_Set_Experience},
	{"set_fear", Unit_Set_Fear},
	{"set_firepower", Unit_Set_Firepower},
	{"set_group", Unit_Set_Group},
	{"set_owner", Unit_Set_Owner},
	{"set_rank", Unit_Set_Rank},
	{"set_speed", Unit_Set_Speed},
	{"speed", Unit_Speed},
	{"stop", Unit_Stop},
	{"stun", Unit_Stun},
	{"target", Unit_Target},
	{"teleport", Unit_Teleport},
	{"tiberium", Unit_Tiberium},
	{"tiberium_value", Unit_Tiberium_Value},
	{"turn", Unit_Turn},
	{"uncloak", Unit_Uncloak},
	{"unload", Unit_Unload},
	{nullptr, nullptr},
};

}


void Add_Unit_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::OBJECT_TYPE, METHODS);
}

}
