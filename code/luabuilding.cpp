/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for buildings and production.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "_rules.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "factory.h"
#include "globals.h"
#include "house.h"
#include "mouse.h"
#include "rules.h"
#include "techno.h"
#include "techtype.h"

#include "prodfail.hh"

#include <iterator>

namespace LuaApi
{

namespace {

int Building_Switch(lua_State * lua, bool ison)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, ison ? "turn_on" : "turn_off", {building->Fetch_ID()});
	if (!building->IsInLimbo && !building->Class->IsFirestormWall) {
		if (ison) {
			building->Turn_On();
		} else {
			building->Turn_Off();
		}
	}
	return(Push_Result(lua, building->IsOn == ison));
}


int Building_Turn_On(lua_State * lua)
{
	return(Building_Switch(lua, true));
}


int Building_Turn_Off(lua_State * lua)
{
	return(Building_Switch(lua, false));
}


int Building_Is_Powered(lua_State * lua)
{
	return(Push_Result(lua, Check_Building(lua, 1)->Is_Powered_On()));
}


int Building_Repair(lua_State * lua)
{
	luaL_checktype(lua, 2, LUA_TBOOLEAN);
	bool const ison = lua_toboolean(lua, 2) != 0;
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "repair", {building->Fetch_ID(), ison});
	if (!ison || (!building->IsInLimbo && building->Can_Repair())) {
		building->Repair(ison ? 1 : 0);
	}
	return(Push_Result(lua, building->IsRepairing == ison));
}


int Building_Sell(lua_State * lua)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "sell", {building->Fetch_ID()});
	if (building->IsInLimbo || !building->Can_Demolish()) {
		return(Push_Result(lua, false));
	}
	building->Sell_Back();
	return(Push_Result(lua, true));
}


int Building_Set_Primary(lua_State * lua)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "set_primary", {building->Fetch_ID()});
	unsigned const served = building->Class->Served_Categories();
	if (served == 0 || building->IsInLimbo) {
		return(Push_Result(lua, false));
	}

	// Toggling a building that is already primary would clear it.
	if ((building->PrimaryCategories & served) != served) {
		building->Toggle_Primary();
	}
	return(Push_Result(lua, building->IsLeader));
}


int Building_Power_Output(lua_State * lua)
{
	lua_pushinteger(lua, Check_Building(lua, 1)->Power_Output());
	return(1);
}


int Building_Power_Drain(lua_State * lua)
{
	lua_pushinteger(lua, Check_Building(lua, 1)->Power_Drain());
	return(1);
}


int Building_Upgrades(lua_State * lua)
{
	BuildingClass const * const building = Check_Building(lua, 1);
	lua_newtable(lua);
	int count = 0;
	for (BuildingTypeClass const * const upgrade : building->Upgrades) {
		if (upgrade != nullptr) {
			lua_pushstring(lua, upgrade->Name());
			lua_rawseti(lua, -2, ++count);
		}
	}
	return(1);
}


int Building_Add_Upgrade(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	if (type->Fetch_RTTI() != RTTI_BUILDINGTYPE) {
		return(luaL_error(lua, "%s is not a building upgrade", type->Name()));
	}
	BuildingTypeClass const * const upgrade = static_cast<BuildingTypeClass const *>(type);
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "add_upgrade", building->Fetch_ID(), type->Name());
	if (building->IsInLimbo || upgrade->PowersUpBuilding.empty() || !building->Can_Upgrade(upgrade, building->House)) {
		return(Push_Result(lua, false));
	}

	// The engine writes to the upgrade list even when the building type has no room in it.
	if (building->UpgradeLevel >= building->Class->Upgrades && building->Class != Rule->WallTower) {
		return(Push_Result(lua, false));
	}

	// Placing the upgrade on the building installs it, and deletes the object placed.
	int const level = building->UpgradeLevel;
	BuildingClass * const object = new BuildingClass(upgrade, building->House);
	if (!object->Unlimbo(building->Center_Coord())) {
		delete object;
	}
	return(Push_Result(lua, building->UpgradeLevel > level));
}


int Building_Remove_Upgrade(lua_State * lua)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "remove_upgrade", {building->Fetch_ID()});
	bool const isremoved = building->Remove_Upgrade();
	if (isremoved) {
		building->House->RecalcPower = true;
		building->House->RecalcRadar = true;
		building->House->IsRecalcNeeded = true;
		Adjust_House_Power(building->House);
	}
	return(Push_Result(lua, isremoved));
}


int Building_Is_Gate_Open(lua_State * lua)
{
	BuildingClass const * const building = Check_Building(lua, 1);
	return(Push_Result(lua, building->Class->IsGate && building->Is_Gate_Open()));
}


// The gate closes again by itself.
int Building_Open_Gate(lua_State * lua)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "open_gate", {building->Fetch_ID()});
	if (!building->Class->IsGate || building->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	building->Open_Gate();
	return(Push_Result(lua, true));
}


int Building_Rally_Point(lua_State * lua)
{
	Push_Target(lua, Check_Building(lua, 1)->ArchiveTarget);
	return(1);
}


int Building_Set_Rally_Point(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "set_rally_point", building->Fetch_ID(), cell);
	building->Assign_Archive_Target(&Map[cell]);
	return(0);
}


int Building_Undeploy(lua_State * lua)
{
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "undeploy", {building->Fetch_ID()});
	if (!building->IsInLimbo) {
		building->Undeploy();
	}
	return(Push_Result(lua, building->IsUndeploying));
}


int House_Produce(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	HouseClass * const house = Check_House(lua, 1);
	Begin_Change(lua, "produce", house->HeapID, type->Name());

	FactoryClass const * const factory = house->Production.Shared_Factory(type->Production_Queue());
	TechnoClass const * const object = factory != nullptr && factory->Is_Suspended() ? factory->Get_Object() : nullptr;
	bool const isresuming = object != nullptr && object->TClass == type;
	if (house->IsDefeated || (!isresuming && house->Can_Build(type, false, false) == 0)) {
		lua_pushliteral(lua, "illegal");
		return(1);
	}

	// No one would place a building that a computer house makes this way.
	ProdFailType result = PROD_CANT;
	if (type->Fetch_RTTI() != RTTI_BUILDINGTYPE || house->Is_Human_Player()) {
		result = house->Begin_Production(type->Fetch_RTTI(), type->Fetch_Heap_ID());
	}
	lua_pushstring(lua, result == PROD_OK ? "ok" : result == PROD_ILLEGAL ? "illegal" : "cant");
	return(1);
}


int House_Factory(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	FactoryClass const * const factory = house->Factory_Producing_This(type);
	if (factory == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, FACTORY_TYPE, factory->Fetch_ID());
	}
	return(1);
}


// ---- Factories ----

// A factory is deleted when its production ends, so a handle often outlives it.
FactoryClass * Find_Factory(lua_State * lua, int index)
{
	Script::Charge(lua, 5 + Factories.Count() / 4);
	int const id = Script::Handle_ID(lua, index, FACTORY_TYPE);
	for (int entry = 0; entry < Factories.Count(); entry++) {
		if (Factories[entry]->Fetch_ID() == id) {
			return(Factories[entry]->Get_Object() != nullptr ? Factories[entry] : nullptr);
		}
	}
	return(nullptr);
}


FactoryClass * Check_Factory(lua_State * lua, int index)
{
	FactoryClass * const factory = Find_Factory(lua, index);
	if (factory == nullptr) {
		luaL_error(lua, "this production has ended; check :is_valid() first");
	}
	return(factory);
}


int Factory_Is_Valid(lua_State * lua)
{
	return(Push_Result(lua, Find_Factory(lua, 1) != nullptr));
}


int Factory_Progress(lua_State * lua)
{
	lua_pushinteger(lua, Check_Factory(lua, 1)->Completion() * 100 / FactoryClass::STEP_COUNT);
	return(1);
}


int Factory_Pause(lua_State * lua)
{
	FactoryClass * const factory = Check_Factory(lua, 1);
	HouseClass * const house = factory->Get_House();
	ProductionQueueType const queue = factory->Get_Object()->Techno_Type_Class()->Production_Queue();
	Begin_Change(lua, "pause", {factory->Fetch_ID()});
	if (house->Production.Shared_Factory(queue) != factory) {
		return(Push_Result(lua, false));
	}
	return(Push_Result(lua, house->Suspend_Production(queue) == PROD_OK));
}


// Lists the units that wait behind the one in production.
int Factory_Queue(lua_State * lua)
{
	FactoryClass const * const factory = Check_Factory(lua, 1);
	lua_newtable(lua);
	for (int index = 0; index < factory->Queue().Count(); index++) {
		lua_pushstring(lua, factory->Queue()[index]->Name());
		lua_rawseti(lua, -2, index + 1);
	}
	return(1);
}


int Factory_Remove(lua_State * lua)
{
	TechnoTypeClass const * const type = Check_Type(lua, 2);
	FactoryClass * const factory = Check_Factory(lua, 1);
	Begin_Change(lua, "remove_from_queue", factory->Fetch_ID(), std::string(type->Name()));
	bool const isremoved = factory->Remove_From_Queue(type);
	if (isremoved && factory->Get_House() == PlayerPtr) {
		Map.Column[1].Flag_To_Redraw();
	}
	return(Push_Result(lua, isremoved));
}


// Returns false for a computer building's own production, which the computer would restart.
int Factory_Cancel(lua_State * lua)
{
	FactoryClass * const factory = Check_Factory(lua, 1);
	HouseClass * const house = factory->Get_House();
	ProductionQueueType const queue = factory->Get_Object()->Techno_Type_Class()->Production_Queue();
	Begin_Change(lua, "cancel_production", {factory->Fetch_ID()});
	if (house->Production.Shared_Factory(queue) != factory) {
		return(Push_Result(lua, false));
	}
	return(Push_Result(lua, house->Abandon_Production(queue, -1) == PROD_OK));
}


constexpr char const * LIGHT_MODES[] = {"still", "sweep", "circle", "follow", nullptr};
static_assert(std::size(LIGHT_MODES) == LIGHT_BEHAVIOR_COUNT + 1);


int Building_Searchlight(lua_State * lua)
{
	BuildingClass const * const building = Check_Building(lua, 1);
	int const mode = building->BuildingLight != nullptr ? building->BuildingLight->Behavior : -1;
	if (mode < 0 || mode >= LIGHT_BEHAVIOR_COUNT) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, LIGHT_MODES[mode]);
	}
	return(1);
}


// Returns false for a building without a searchlight.
int Building_Set_Searchlight(lua_State * lua)
{
	int const mode = luaL_checkoption(lua, 2, nullptr, LIGHT_MODES);
	BuildingClass * const building = Check_Building(lua, 1);
	Begin_Change(lua, "set_searchlight", {building->Fetch_ID(), mode});
	if (building->BuildingLight == nullptr || building->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	building->BuildingLight->Set_Behavior_Type(LightBehaviorType(mode));
	return(Push_Result(lua, true));
}


constexpr luaL_Reg BUILDING_METHODS[] = {
	{"add_upgrade", Building_Add_Upgrade},
	{"is_gate_open", Building_Is_Gate_Open},
	{"is_powered", Building_Is_Powered},
	{"open_gate", Building_Open_Gate},
	{"power_drain", Building_Power_Drain},
	{"power_output", Building_Power_Output},
	{"rally_point", Building_Rally_Point},
	{"remove_upgrade", Building_Remove_Upgrade},
	{"repair", Building_Repair},
	{"searchlight", Building_Searchlight},
	{"sell", Building_Sell},
	{"set_primary", Building_Set_Primary},
	{"set_rally_point", Building_Set_Rally_Point},
	{"set_searchlight", Building_Set_Searchlight},
	{"turn_off", Building_Turn_Off},
	{"turn_on", Building_Turn_On},
	{"undeploy", Building_Undeploy},
	{"upgrades", Building_Upgrades},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"factory", House_Factory},
	{"produce", House_Produce},
	{nullptr, nullptr},
};

constexpr luaL_Reg FACTORY_METHODS[] = {
	{"cancel", Factory_Cancel},
	{"is_valid", Factory_Is_Valid},
	{"pause", Factory_Pause},
	{"progress", Factory_Progress},
	{"queue", Factory_Queue},
	{"remove", Factory_Remove},
	{nullptr, nullptr},
};

}


void Add_Building_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::OBJECT_TYPE, BUILDING_METHODS);
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
	Script::Create_Handle_Type(lua, FACTORY_TYPE, FACTORY_METHODS);
}

}
