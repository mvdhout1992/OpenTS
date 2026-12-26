/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions that read the rules. Scripts can't change the rules, because a saved
// match does not hold changes to them.

#include "always.h"

#include "luaapi.h"

#include "_warhead.h"
#include "_weapon.h"
#include "globals.h"
#include "modscript.h"
#include "techtype.h"
#include "warhead.h"
#include "weapon.h"

namespace LuaApi
{

namespace {

constexpr char const * WARHEAD_TYPE = "warhead";
constexpr char const * WEAPON_TYPE = "weapon";


template<class T>
int Find_Index(DynamicVectorClass<T *> const & types, T const * type)
{
	for (int index = 0; index < types.Count(); index++) {
		if (types[index] == type) {
			return(index);
		}
	}
	return(-1);
}


template<class T>
void Push_Entry(lua_State * lua, char const * handle, DynamicVectorClass<T *> const & types, T const * type)
{
	int const index = type != nullptr ? Find_Index(types, type) : -1;
	if (index < 0) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, handle, index);
	}
}


template<class T>
T const & Check_Entry(lua_State * lua, char const * handle, DynamicVectorClass<T *> const & types)
{
	Script::Charge(lua, 5);
	int const index = Script::Handle_ID(lua, 1, handle);
	if (index < 0 || index >= types.Count() || types[index] == nullptr) {
		luaL_error(lua, "%s %d no longer exists", handle, index);
	}
	return(*types[index]);
}


// Reads the section's Lua.<key> entry, and returns nil when there is none.
int Push_Rules_Key(lua_State * lua, char const * section)
{
	std::string const * const value = ModScript::Find_Rules_Key(section, luaL_checkstring(lua, 2));
	if (value == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Ini_Value(lua, *value);
	}
	return(1);
}


int Rules_Type(lua_State * lua)
{
	char const * const name = luaL_checkstring(lua, 1);
	Script::Charge(lua, 20 + TechnoTypes.Count() / 8);
	Push_Entry<TechnoTypeClass>(lua, TYPE_TYPE, TechnoTypes, Find_Type(name));
	return(1);
}


// ---- Types ----

TechnoTypeClass const & Check_Self(lua_State * lua)
{
	return(Check_Entry(lua, TYPE_TYPE, TechnoTypes));
}


int Push_Number(lua_State * lua, int value)
{
	lua_pushinteger(lua, value);
	return(1);
}


int Type_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Self(lua).Name());
	return(1);
}


int Type_Weapon(lua_State * lua)
{
	int const slot = Check_Range(lua, 2, 1, TechnoTypeClass::WEAPON_SLOT_COUNT);
	TechnoTypeClass const & type = Check_Self(lua);

	// Get_Weapon would return the first weapon for an empty third slot.
	Push_Entry<WeaponTypeClass>(lua, WEAPON_TYPE, Weapons, type.Weapons[slot - 1].Weapon);
	return(1);
}


// ---- Weapons and warheads ----

int Weapon_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).Name());
	return(1);
}


int Weapon_Damage(lua_State * lua)
{
	return(Push_Number(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).Attack));
}


int Weapon_Reload(lua_State * lua)
{
	return(Push_Number(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).ROF));
}


int Weapon_Range(lua_State * lua)
{
	return(Push_Number(lua, int(Check_Entry(lua, WEAPON_TYPE, Weapons).Range)));
}


int Weapon_Warhead(lua_State * lua)
{
	Push_Entry<WarheadTypeClass>(lua, WARHEAD_TYPE, Warheads, Check_Entry(lua, WEAPON_TYPE, Weapons).WarheadPtr);
	return(1);
}


int Warhead_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).Name());
	return(1);
}


RTTIType Object_Kind(TechnoTypeClass const & type)
{
	switch (type.Fetch_RTTI()) {
		case RTTI_AIRCRAFTTYPE: return(RTTI_AIRCRAFT);
		case RTTI_BUILDINGTYPE: return(RTTI_BUILDING);
		case RTTI_INFANTRYTYPE: return(RTTI_INFANTRY);
		default:                return(RTTI_UNIT);
	}
}


int Warhead_Percent_Against(lua_State * lua)
{
	TechnoTypeClass const & target = *Check_Type(lua, 2);
	WarheadTypeClass const & warhead = Check_Entry(lua, WARHEAD_TYPE, Warheads);
	double const modifier = warhead.Modifier_Against(target.Armor) * warhead.Kind_Modifier(Object_Kind(target));
	lua_pushinteger(lua, int(modifier * 100.0 + 0.5));
	return(1);
}


constexpr luaL_Reg RULES_FUNCTIONS[] = {
	{"type", Rules_Type},
	{nullptr, nullptr},
};

constexpr luaL_Reg TYPE_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Self(lua).Name()));}},
	{"weapon", Type_Weapon},
	{nullptr, nullptr},
};

constexpr luaL_Reg TYPE_FIELDS[] = {
	{"ammo", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxAmmo));}},
	{"cost", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).Cost));}},
	{"max_health", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxStrength));}},
	{"name", Type_Name},
	{"passengers", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxPassengers));}},
	{"sight", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).SightRange));}},
	{"tech_level", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).Level));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg WEAPON_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).Name()));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg WEAPON_FIELDS[] = {
	{"damage", Weapon_Damage},
	{"name", Weapon_Name},
	{"range", Weapon_Range},
	{"reload", Weapon_Reload},
	{"warhead", Weapon_Warhead},
	{nullptr, nullptr},
};

constexpr luaL_Reg WARHEAD_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).Name()));}},
	{"percent_against", Warhead_Percent_Against},
	{nullptr, nullptr},
};

constexpr luaL_Reg WARHEAD_FIELDS[] = {
	{"name", Warhead_Name},
	{nullptr, nullptr},
};

}


void Add_Rules_Types(lua_State * lua)
{
	Script::Create_Handle_Type(lua, TYPE_TYPE, TYPE_METHODS, TYPE_FIELDS);
	Script::Create_Handle_Type(lua, WEAPON_TYPE, WEAPON_METHODS, WEAPON_FIELDS);
	Script::Create_Handle_Type(lua, WARHEAD_TYPE, WARHEAD_METHODS, WARHEAD_FIELDS);
}


void Add_Rules_Functions(lua_State * lua)
{
	luaL_newlib(lua, RULES_FUNCTIONS);
	lua_setfield(lua, -2, "rules");
}

}
