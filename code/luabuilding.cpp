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

#include "building.h"
#include "builtype.h"
#include "factory.h"
#include "globals.h"
#include "house.h"
#include "techno.h"
#include "techtype.h"

#include "prodfail.hh"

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
	if ((type->Fetch_RTTI() == RTTI_BUILDINGTYPE && !house->Is_Human_Player())
			|| house->Begin_Production(type->Fetch_RTTI(), type->Fetch_Heap_ID()) != PROD_OK) {
		lua_pushliteral(lua, "cant");
		return(1);
	}
	lua_pushliteral(lua, "ok");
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


constexpr luaL_Reg BUILDING_METHODS[] = {
	{"is_powered", Building_Is_Powered},
	{"repair", Building_Repair},
	{"sell", Building_Sell},
	{"set_primary", Building_Set_Primary},
	{"turn_off", Building_Turn_Off},
	{"turn_on", Building_Turn_On},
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
