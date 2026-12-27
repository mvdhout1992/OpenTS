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
#include "_rules.h"
#include "base.h"
#include "building.h"
#include "builtype.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "mouse.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"
#include "utracker.h"

namespace LuaApi
{

namespace {

constexpr int MAX_MESSAGE_FRAMES = 100000;
constexpr int MAX_PLAN = 500;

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


int House_Enemy(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	Push_House(lua, Find_House(house->Enemy));
	return(1);
}


int House_Kills(lua_State * lua)
{
	lua_pushinteger(lua, Check_House(lua, 1)->Total_Kills());
	return(1);
}


int House_Losses(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	lua_pushinteger(lua, house->UnitsLost + house->BuildingsLost);
	return(1);
}


// Lets the computer create teams from the map's AI triggers.
int House_Set_AI_Triggers(lua_State * lua)
{
	luaL_checktype(lua, 2, LUA_TBOOLEAN);
	bool const ison = lua_toboolean(lua, 2) != 0;
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "set_ai_triggers", {house->HeapID, ison});
	house->IsAITriggersOn = ison;
	return(0);
}


int House_Set_Base_Building(lua_State * lua)
{
	luaL_checktype(lua, 2, LUA_TBOOLEAN);
	bool const ison = lua_toboolean(lua, 2) != 0;
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "set_base_building", {house->HeapID, ison});
	house->IsBaseBuilding = ison;
	if (ison && house->ConYards.Count() > 0) {
		Cell const cell = house->ConYards[0]->Get_Coord().As_Cell();
		house->Center = Coord(cell);
		house->Base.PlacementCenter = cell;
	}
	return(0);
}


int House_Sell_All(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "sell_all", {house->HeapID});
	house->Fire_Sale();
	return(0);
}


int House_Hunt(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "hunt", {house->HeapID});
	house->All_To_Hunt();
	return(0);
}


int House_Cost(lua_State * lua)
{
	return(Push_Percent(lua, Check_House(lua, 1)->CostBias));
}


int House_Build_Time(lua_State * lua)
{
	return(Push_Percent(lua, Check_House(lua, 1)->BuildSpeedBias));
}


int House_Set_Cost(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 1, 10000);
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "set_cost", {house->HeapID, percent});
	house->CostBias = percent / 100.0;
	return(0);
}


int House_Set_Build_Time(lua_State * lua)
{
	int const percent = Check_Range(lua, 2, 1, 10000);
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "set_build_time", {house->HeapID, percent});
	house->BuildSpeedBias = percent / 100.0;
	return(0);
}


// An observer and a defeated player keep the whole map.
int House_Shroud_Map(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "shroud_map", {house->HeapID});
	if (house->Sees_Whole_Map()) {
		return(Push_Result(lua, false));
	}
	Map.Shroud_The_Map(house);
	return(Push_Result(lua, true));
}


int House_Reveal_Map(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "reveal_map", {house->HeapID});
	Map.Reveal_The_Map(house, false);
	return(0);
}


// Uses no text from Language.dll, which can be in another language on another machine.
int House_Player_Name(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	if (Session.QuickMatch) {
		lua_pushfstring(lua, "Player %d", int(house->HeapID) + 1);
	} else {
		lua_pushstring(lua, house->Is_Human_Player() ? static_cast<char const *>(house->IniName) : "Computer");
	}
	return(1);
}


void Push_Node(lua_State * lua, BaseClass const & base, int index)
{
	BaseNodeClass const & node = base.Nodes[index];
	lua_newtable(lua);
	if (node.Type >= STRUCT_FIRST && node.Type < BuildingTypes.Count()) {
		lua_pushstring(lua, BuildingTypes[node.Type]->Name());
		lua_setfield(lua, -2, "type");
	}
	if (node.CellID != Cell(0, 0) && Is_On_Map(Script::CellType{node.CellID.X, node.CellID.Y})) {
		Push_Cell(lua, node.CellID);
		lua_setfield(lua, -2, "cell");
	}
	lua_pushboolean(lua, base.Is_Built(index));
	lua_setfield(lua, -2, "built");
}


// Lists what a computer house wants to build, in order. A defense has no type or cell until
// the computer has chosen them.
int House_Base_Plan(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	Script::Charge(lua, house->Base.Nodes.Count() * 10);
	lua_newtable(lua);
	for (int index = 0; index < house->Base.Nodes.Count(); index++) {
		Push_Node(lua, house->Base, index);
		lua_rawseti(lua, -2, index + 1);
	}
	return(1);
}


int House_Next_Building(lua_State * lua)
{
	HouseClass * const house = Check_House(lua, 1);
	Script::Charge(lua, house->Base.Nodes.Count() * 5);
	int const index = house->Base.Next_Buildable_Index();
	if (index < 0) {
		lua_pushnil(lua);
	} else {
		Push_Node(lua, house->Base, index);
	}
	return(1);
}


int House_Can_Build(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	return(Push_Result(lua, !house->IsDefeated && house->Can_Build(type, false, false) > 0));
}


// A radar building that is switched on and has power, or free radar from the map.
int House_Has_Radar(lua_State * lua)
{
	HouseClass const * const house = Check_House(lua, 1);
	Script::Charge(lua, Buildings.Count() / 4);
	bool hasradar = Scen->IsFreeRadar;
	for (int index = 0; index < Buildings.Count() && !hasradar; index++) {
		BuildingClass const * const building = Buildings[index];
		hasradar = building->House == house && building->IsActive && !building->IsInLimbo && building->Class->IsRadar
			&& building->IsOn && building->StunDuration == 0 && house->Power_Fraction() >= 1;
	}
	return(Push_Result(lua, hasradar));
}


int House_Factory_Count(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	lua_pushinteger(lua, Check_House(lua, 1)->Production.Factory_Count(type->Production_Queue()));
	return(1);
}


// What a computer house has chosen to build next in the queue that this type uses.
int House_AI_Choice(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	Push_Type(lua, Check_House(lua, 1)->Production.Choice(type->Production_Queue()));
	return(1);
}


// How dangerous the computer thinks that the area around the cell is for this house.
int House_Threat(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	lua_pushinteger(lua, Map.Cell_Threat(cell, *Check_House(lua, 1)));
	return(1);
}


int Push_Total(lua_State * lua, UnitTrackerClass * (*read)(HouseClass const & house, RTTIType kind))
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	UnitTrackerClass * const tracker = read(*Check_House(lua, 1), type->Fetch_RTTI());
	int const index = type->Fetch_Heap_ID();
	lua_pushinteger(lua, tracker != nullptr && index >= 0 && index < tracker->Get_Unit_Count() ? tracker->Get_All_Totals()[index] : 0);
	return(1);
}


int House_Total_Built(lua_State * lua)
{
	return(Push_Total(lua, [](HouseClass const & house, RTTIType kind) {
		switch (kind) {
			case RTTI_AIRCRAFTTYPE: return(house.AircraftTotals);
			case RTTI_BUILDINGTYPE: return(house.BuildingTotals);
			case RTTI_INFANTRYTYPE: return(house.InfantryTotals);
			default:                return(house.UnitTotals);
		}
	}));
}


int House_Total_Destroyed(lua_State * lua)
{
	return(Push_Total(lua, [](HouseClass const & house, RTTIType kind) {
		switch (kind) {
			case RTTI_AIRCRAFTTYPE: return(house.DestroyedAircraft);
			case RTTI_BUILDINGTYPE: return(house.DestroyedBuildings);
			case RTTI_INFANTRYTYPE: return(house.DestroyedInfantry);
			default:                return(house.DestroyedUnits);
		}
	}));
}


int House_Total_Captured(lua_State * lua)
{
	return(Push_Total(lua, [](HouseClass const & house, RTTIType kind) {
		return(kind == RTTI_BUILDINGTYPE ? house.CapturedBuildings : static_cast<UnitTrackerClass *>(nullptr));
	}));
}


// Without a cell, the computer picks the place itself. Without a position, the building comes last.
int House_Add_To_Plan(lua_State * lua)
{
	bool const hascell = !lua_isnoneornil(lua, 3);
	Cell const cell = hascell ? Check_Cell(lua, 3) : Cell(0, 0);
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	HouseClass * const house = Check_House(lua, 1);
	int const count = house->Base.Nodes.Count();
	int const position = lua_isnoneornil(lua, 4) ? count + 1 : Check_Range(lua, 4, 1, count + 1);
	if (type->Fetch_RTTI() != RTTI_BUILDINGTYPE) {
		return(luaL_error(lua, "%s is not a building", type->Name()));
	}
	Begin_Change(lua, "add_to_plan", house->HeapID, std::string(type->Name()) + " " + std::to_string(position));
	if (count >= MAX_PLAN) {
		return(Push_Result(lua, false));
	}
	BaseNodeClass const node(StructType(type->Fetch_Heap_ID()), cell);
	return(Push_Result(lua, position > count ? house->Base.Nodes.Add(node) : house->Base.Nodes.Insert(position - 1, node)));
}


int House_Remove_From_Plan(lua_State * lua)
{
	int const position = Script::Check_Int(lua, 2);
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "remove_from_plan", {house->HeapID, position});
	if (position < 1 || position > house->Base.Nodes.Count()) {
		return(Push_Result(lua, false));
	}
	house->Base.Nodes.Delete_Index(position - 1);
	return(Push_Result(lua, true));
}


// Every machine runs this, but only the house's own player sees the text.
int House_Show_Message(lua_State * lua)
{
	std::string const text = luaL_checkstring(lua, 2);
	luaL_checktype(lua, 3, LUA_TTABLE);
	int frames = int(Rule->MessageDelay * TICKS_PER_MINUTE);
	if (lua_getfield(lua, 3, "frames") != LUA_TNIL) {
		frames = Check_Range(lua, -1, 1, MAX_MESSAGE_FRAMES);
	}
	lua_getfield(lua, 3, "color");
	HouseClass const * const color = lua_isnil(lua, -1) ? nullptr : Check_House(lua, lua_gettop(lua));
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "show_message", house->HeapID, text);
	if (house == PlayerPtr) {
		Session.Messages.Add_Message(nullptr, 0, text.c_str(), (color != nullptr ? color : house)->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), frames);
	}
	return(0);
}


int Game_Mode(lua_State * lua)
{
	Script::Check_Running(lua);
	switch (Session.Type) {
		case GAME_NORMAL:   lua_pushliteral(lua, "campaign"); break;
		case GAME_SKIRMISH: lua_pushliteral(lua, "skirmish"); break;
		default:            lua_pushliteral(lua, "network"); break;
	}
	return(1);
}


constexpr luaL_Reg GAME_FUNCTIONS[] = {
	{"mode", Game_Mode},
	{nullptr, nullptr},
};

constexpr luaL_Reg METHODS[] = {
	{"add_to_plan", House_Add_To_Plan},
	{"ai_choice", House_AI_Choice},
	{"base_cell", House_Base_Cell},
	{"base_plan", House_Base_Plan},
	{"build_time", House_Build_Time},
	{"can_build", House_Can_Build},
	{"cost", House_Cost},
	{"count", House_Count},
	{"defeat", House_Defeat},
	{"enemy", House_Enemy},
	{"factory_count", House_Factory_Count},
	{"has_radar", House_Has_Radar},
	{"hunt", House_Hunt},
	{"is_ally", House_Is_Ally},
	{"kills", House_Kills},
	{"losses", House_Losses},
	{"make_ally", House_Make_Ally},
	{"make_enemy", House_Make_Enemy},
	{"next_building", House_Next_Building},
	{"player_name", House_Player_Name},
	{"power_drain", House_Power_Drain},
	{"power_output", House_Power_Output},
	{"remove_from_plan", House_Remove_From_Plan},
	{"reveal_map", House_Reveal_Map},
	{"score", House_Score},
	{"sell_all", House_Sell_All},
	{"set_ai_triggers", House_Set_AI_Triggers},
	{"set_base_building", House_Set_Base_Building},
	{"set_build_time", House_Set_Build_Time},
	{"set_cost", House_Set_Cost},
	{"show_message", House_Show_Message},
	{"shroud_map", House_Shroud_Map},
	{"threat", House_Threat},
	{"total_built", House_Total_Built},
	{"total_captured", House_Total_Captured},
	{"total_destroyed", House_Total_Destroyed},
	{"win", House_Win},
	{nullptr, nullptr},
};

}


void Add_House_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::HOUSE_TYPE, METHODS);
}


void Add_House_Functions(lua_State * lua)
{
	Add_To_Global(lua, "game", GAME_FUNCTIONS);
}

}
