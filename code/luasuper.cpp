/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for superweapons, explosions and ion storms.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "_rules.h"
#include "_weapon.h"
#include "anim.h"
#include "cell.h"
#include "combat.h"
#include "globals.h"
#include "house.h"
#include "ion.h"
#include "ionblast.h"
#include "mouse.h"
#include "rules.h"
#include "super.h"
#include "suprtype.h"
#include "warhead.h"
#include "weapon.h"

namespace LuaApi
{

namespace {

constexpr int HOUSE_SHIFT = 16;
constexpr int SUPER_MASK = (1 << HOUSE_SHIFT) - 1;
constexpr int MAX_STORM_FRAMES = 1000000;
constexpr int MAX_EXPLOSION_RADIUS = 32;
constexpr int MAX_EXPLOSION_DAMAGE = 100000;


SuperClass * Check_Super(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5);
	int const id = Script::Handle_ID(lua, 1, SUPER_TYPE);
	HouseClass const * const house = Find_House(id >> HOUSE_SHIFT);
	int const index = id & SUPER_MASK;
	if (house == nullptr || index >= house->SuperWeapon.Count() || house->SuperWeapon[index] == nullptr) {
		luaL_error(lua, "superweapon %d no longer exists", id);
	}
	return(house->SuperWeapon[index]);
}


void Begin_Super(lua_State * lua, char const * name)
{
	Begin_Change(lua, name, {Script::Handle_ID(lua, 1, SUPER_TYPE)});
}


int House_Superweapon(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	for (int index = 0; index < house->SuperWeapon.Count(); index++) {
		SuperClass const * const super = house->SuperWeapon[index];
		if (super != nullptr && stricmp(super->Class->Name(), name.c_str()) == 0) {
			Script::Push_Handle(lua, SUPER_TYPE, (house->HeapID << HOUSE_SHIFT) | index);
			return(1);
		}
	}
	lua_pushnil(lua);
	return(1);
}


int Super_Grant(lua_State * lua)
{
	bool const isonce = lua_toboolean(lua, 2) != 0;
	SuperClass * const super = Check_Super(lua);
	Begin_Super(lua, isonce ? "grant_once" : "grant");
	if (super->Is_Present()) {
		return(Push_Result(lua, false));
	}
	super->Enable(isonce, false);
	if (!isonce) {
		super->NeedsBuilding = false;
	}
	if (super->House == PlayerPtr) {
		Map.Add(RTTI_SPECIAL, super->Class->HeapID);
		Map.Column[1].Flag_To_Redraw();
	}
	return(Push_Result(lua, true));
}


int Super_Remove(lua_State * lua)
{
	SuperClass * const super = Check_Super(lua);
	Begin_Super(lua, "remove_superweapon");
	bool const isremoved = super->Remove();
	if (isremoved) {
		super->House->IsRecalcNeeded = true;
		if (super->House == PlayerPtr) {
			if (Map.IsTargettingMode == super->Class->HeapID) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			Map.Column[1].Flag_To_Redraw();
		}
	}
	return(Push_Result(lua, isremoved));
}


int Super_Charge(lua_State * lua)
{
	SuperClass * const super = Check_Super(lua);
	Begin_Super(lua, "charge");
	super->Forced_Charge(super->House == PlayerPtr);
	return(Push_Result(lua, super->Is_Ready()));
}


int Super_Time_Left(lua_State * lua)
{
	SuperClass const * const super = Check_Super(lua);
	lua_pushinteger(lua, super->Is_Present() && !super->Is_Ready() ? int(super->Control.Value()) : 0);
	return(1);
}


int Super_Set_Paused(lua_State * lua)
{
	luaL_checktype(lua, 2, LUA_TBOOLEAN);
	bool const ispaused = lua_toboolean(lua, 2) != 0;
	SuperClass * const super = Check_Super(lua);
	Begin_Super(lua, ispaused ? "pause_superweapon" : "resume_superweapon");
	super->Suspend(ispaused);
	return(Push_Result(lua, super->Is_Suspended() == ispaused));
}


int Super_Is_Ready(lua_State * lua)
{
	return(Push_Result(lua, Check_Super(lua)->Is_Ready()));
}


// A one-shot missile takes its bullet from this weapon without checking that it exists.
bool Has_Missile(SuperClass const & super)
{
	switch (super.Class->Type) {
		case SUPER_CHEM_MISSILE:
			return(WeaponTypeClass::From_Name("ChemLauncher") != WEAPON_NONE);

		case SUPER_MULTI_MISSILE:
			return(WeaponTypeClass::From_Name("MultiLauncher") != WEAPON_NONE);

		default:
			return(true);
	}
}


int Super_Fire(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	SuperClass * const super = Check_Super(lua);
	Begin_Change(lua, "fire", Script::Handle_ID(lua, 1, SUPER_TYPE), cell);
	if (!super->Is_Present() || !super->Is_Ready() || !super->Is_In_Range(cell) || (super->Is_One_Time() && !Has_Missile(*super))) {
		return(Push_Result(lua, false));
	}
	if (super->Is_Refused(cell)) {
		return(Push_Result(lua, false));
	}
	super->Discharged(super->House == PlayerPtr, cell);
	return(Push_Result(lua, true));
}


// ---- world ----

int World_Explosion(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	luaL_checktype(lua, 2, LUA_TTABLE);
	lua_getfield(lua, 2, "damage");
	int const damage = Check_Range(lua, -1, 1, MAX_EXPLOSION_DAMAGE);
	WarheadTypeClass const * warhead = Rule->C4Warhead;
	if (lua_getfield(lua, 2, "warhead") != LUA_TNIL) {
		warhead = WarheadTypeClass::From_Name(luaL_checkstring(lua, -1));
	}
	if (warhead == nullptr) {
		return(luaL_error(lua, "the rules have no such warhead"));
	}
	int radius = 0;
	if (lua_getfield(lua, 2, "radius") != LUA_TNIL) {
		radius = Check_Range(lua, -1, 1, MAX_EXPLOSION_RADIUS);
	}

	Begin_Change(lua, "explosion", damage, cell);
	Coord const coord = Map[cell].Center_Coord();
	AnimTypeClass const * const anim = Combat_Anim(damage, warhead, Map[cell].Land_Type(), coord);
	if (anim != nullptr) {
		new AnimClass(anim, coord, 0, 1, ShapeFlags_Type(SHAPE_ZGRAD | SHAPE_WIN_REL | SHAPE_CENTER), Get_Explosion_Z(coord));
	}
	if (radius > 0) {
		Wide_Area_Damage(coord, LEPTON(radius * CELL_LEPTON), damage, nullptr, warhead);
	} else {
		Explosion_Damage(coord, damage, nullptr, warhead);
	}
	return(0);
}


int World_Ion_Cannon(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "ion_cannon", 0, cell);
	new IonBlastClass(cell.As_Coord(LEVEL_LEPTON_H * Map[cell].Height));
	return(0);
}


int World_Ion_Storm(lua_State * lua)
{
	int const frames = Check_Range(lua, 1, 1, MAX_STORM_FRAMES);
	Begin_Change(lua, "ion_storm", {frames});
	bool const isactive = IonStormClass::Is_Ion_Storm_Active();
	if (!isactive) {
		IonStormClass::Ion_Storm_Begin(frames);
	}
	return(Push_Result(lua, !isactive));
}


int World_End_Ion_Storm(lua_State * lua)
{
	Begin_Change(lua, "end_ion_storm");
	IonStormClass::Ion_Storm_End();
	return(0);
}


constexpr luaL_Reg HOUSE_METHODS[] = {
	{"superweapon", House_Superweapon},
	{nullptr, nullptr},
};

constexpr luaL_Reg SUPER_METHODS[] = {
	{"charge", Super_Charge},
	{"fire", Super_Fire},
	{"grant", Super_Grant},
	{"is_ready", Super_Is_Ready},
	{"remove", Super_Remove},
	{"set_paused", Super_Set_Paused},
	{"time_left", Super_Time_Left},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"end_ion_storm", World_End_Ion_Storm},
	{"explosion", World_Explosion},
	{"ion_cannon", World_Ion_Cannon},
	{"ion_storm", World_Ion_Storm},
	{nullptr, nullptr},
};

}


void Add_Super_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
	Script::Create_Handle_Type(lua, SUPER_TYPE, SUPER_METHODS);
}


void Add_Super_Functions(lua_State * lua)
{
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
}

}
