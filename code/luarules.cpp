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

#include "_rules.h"
#include "_warhead.h"
#include "_weapon.h"
#include "airctype.h"
#include "armortype.h"
#include "builtype.h"
#include "bullettype.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "modscript.h"
#include "rules.h"
#include "side.h"
#include "suprtype.h"
#include "techtype.h"
#include "typelist.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <iterator>

namespace LuaApi
{

namespace {

constexpr char const * COUNTRY_TYPE = "country";
constexpr char const * SIDE_TYPE = "side";
constexpr char const * WARHEAD_TYPE = "warhead";
constexpr char const * SUPER_CLASS = "superweapon type";
constexpr char const * GENERAL_TYPE = "general rules";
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


// The fields below are nil for a type that is not a building.
BuildingTypeClass const * Self_As_Building(lua_State * lua)
{
	TechnoTypeClass const & type = Check_Self(lua);
	return(type.Fetch_RTTI() == RTTI_BUILDINGTYPE ? static_cast<BuildingTypeClass const *>(&type) : nullptr);
}


int Push_Building_Number(lua_State * lua, int (*read)(BuildingTypeClass const & type))
{
	BuildingTypeClass const * const type = Self_As_Building(lua);
	if (type == nullptr) {
		lua_pushnil(lua);
	} else {
		lua_pushinteger(lua, read(*type));
	}
	return(1);
}


int Push_Building_Flag(lua_State * lua, bool (*read)(BuildingTypeClass const & type))
{
	BuildingTypeClass const * const type = Self_As_Building(lua);
	if (type == nullptr) {
		lua_pushnil(lua);
	} else {
		lua_pushboolean(lua, read(*type));
	}
	return(1);
}


int Type_Kind(lua_State * lua)
{
	switch (Check_Self(lua).Fetch_RTTI()) {
		case RTTI_AIRCRAFTTYPE: lua_pushliteral(lua, "aircraft"); break;
		case RTTI_BUILDINGTYPE: lua_pushliteral(lua, "building"); break;
		case RTTI_INFANTRYTYPE: lua_pushliteral(lua, "infantry"); break;
		default:                lua_pushliteral(lua, "vehicle"); break;
	}
	return(1);
}


int Type_Armor(lua_State * lua)
{
	int const armor = Check_Self(lua).Armor;
	if (armor < 0 || armor >= ArmorTypes.Count()) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, ArmorTypes[armor]->Name());
	}
	return(1);
}


int Type_Deploys_Into(lua_State * lua)
{
	Push_Type(lua, Check_Self(lua).DeploysInto);
	return(1);
}


int Type_Category(lua_State * lua)
{
	ProdCategoryType const category = Check_Self(lua).Production_Queue().Category;
	if (category < PRODCAT_FIRST || category >= Rule->ProductionCategories.Count()) {
		lua_pushnil(lua);
	} else {
		std::string_view const name = Rule->ProductionCategories.Name(category);
		lua_pushlstring(lua, name.data(), name.size());
	}
	return(1);
}


// Lists building names, and the names of groups such as "POWER" as the rules write them.
int Type_Prerequisites(lua_State * lua)
{
	static constexpr char const * GROUPS[] = {"POWER", "FACTORY", "BARRACKS", "RADAR", "TECH", "GDIFACTORY", "NODFACTORY"};
	static_assert(STRUCT_G_NODFACTORY == -int(std::size(GROUPS)));
	TypeList<int> const & list = Check_Self(lua).Prerequisite;
	lua_newtable(lua);
	int count = 0;
	for (int index = 0; index < list.Count(); index++) {
		int const entry = list[index];
		char const * name = nullptr;
		if (entry >= 0 && entry < BuildingTypes.Count()) {
			name = BuildingTypes[entry]->Name();
		} else if (entry < 0 && entry >= STRUCT_G_NODFACTORY) {
			name = GROUPS[-entry - 1];
		}
		if (name != nullptr) {
			lua_pushstring(lua, name);
			lua_rawseti(lua, -2, ++count);
		}
	}
	return(1);
}


// ---- Countries and sides ----

HouseTypeClass const & Check_Country(lua_State * lua)
{
	return(Check_Entry(lua, COUNTRY_TYPE, HouseTypes));
}


SideClass const & Check_Side(lua_State * lua)
{
	return(Check_Entry(lua, SIDE_TYPE, Sides));
}


int House_Country(lua_State * lua)
{
	Push_Entry<HouseTypeClass>(lua, COUNTRY_TYPE, HouseTypes, Check_House(lua, 1)->Class);
	return(1);
}


int Rules_Country(lua_State * lua)
{
	char const * const name = luaL_checkstring(lua, 1);
	Script::Charge(lua, 20);
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (stricmp(HouseTypes[index]->Name(), name) == 0) {
			Script::Push_Handle(lua, COUNTRY_TYPE, index);
			return(1);
		}
	}
	lua_pushnil(lua);
	return(1);
}


int Country_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Country(lua).Name());
	return(1);
}


int Country_Full_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Country(lua).Full_Name());
	return(1);
}


int Country_Side(lua_State * lua)
{
	int const side = Check_Country(lua).Side;
	if (side < 0 || side >= Sides.Count()) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, SIDE_TYPE, side);
	}
	return(1);
}


int Country_Can_Build(lua_State * lua)
{
	TechnoTypeClass const & type = *Check_Type(lua, 2);
	int const country = Check_Country(lua).House;
	return(Push_Result(lua, country >= 0 && country < 32 && (unsigned(type.Get_Ownable()) >> country & 1) != 0));
}


int Side_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Side(lua).Name());
	return(1);
}


int Push_Side_Type(lua_State * lua, TechnoTypeClass const * type)
{
	Push_Type(lua, type);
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


// Nil for a type of another kind.
template<class T>
int Push_Kind_Flag(lua_State * lua, RTTIType kind, bool T::* member)
{
	TechnoTypeClass const & type = Check_Self(lua);
	if (type.Fetch_RTTI() != kind) {
		lua_pushnil(lua);
	} else {
		lua_pushboolean(lua, static_cast<T const &>(type).*member);
	}
	return(1);
}


int Rules_Superweapon(lua_State * lua)
{
	char const * const name = luaL_checkstring(lua, 1);
	Script::Charge(lua, 20);
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		if (stricmp(SuperWeaponTypes[index]->Name(), name) == 0) {
			Script::Push_Handle(lua, SUPER_CLASS, index);
			return(1);
		}
	}
	lua_pushnil(lua);
	return(1);
}


int Super_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Entry(lua, SUPER_CLASS, SuperWeaponTypes).Name());
	return(1);
}


int Super_Kind(lua_State * lua)
{
	static constexpr char const * NAMES[] = {"multi_missile", "em_pulse", "firestorm", "ion_cannon", "hunter_seeker", "chem_missile", "drop_pods"};
	static_assert(std::size(NAMES) == SUPER_COUNT);
	int const kind = Check_Entry(lua, SUPER_CLASS, SuperWeaponTypes).Type;
	if (kind < 0 || kind >= int(std::size(NAMES))) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, NAMES[kind]);
	}
	return(1);
}


int Weapon_Projectile(lua_State * lua)
{
	BulletTypeClass const * const bullet = Check_Entry(lua, WEAPON_TYPE, Weapons).Bullet;
	if (bullet == nullptr) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, bullet->Name());
	}
	return(1);
}


int Push_Projectile_Flag(lua_State * lua, bool BulletTypeClass::* member)
{
	BulletTypeClass const * const bullet = Check_Entry(lua, WEAPON_TYPE, Weapons).Bullet;
	return(Push_Result(lua, bullet != nullptr && bullet->*member));
}


constexpr luaL_Reg RULES_FUNCTIONS[] = {
	{"country", Rules_Country},
	{"superweapon", Rules_Superweapon},
	{"type", Rules_Type},
	{nullptr, nullptr},
};

constexpr luaL_Reg TYPE_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Self(lua).Name()));}},
	{"prerequisites", Type_Prerequisites},
	{"weapon", Type_Weapon},
	{nullptr, nullptr},
};

constexpr luaL_Reg TYPE_FIELDS[] = {
	{"ammo", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxAmmo));}},
	{"armor", Type_Armor},
	{"build_limit", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).BuildLimit));}},
	{"can_land", [](lua_State * lua) {return(Push_Kind_Flag<AircraftTypeClass>(lua, RTTI_AIRCRAFTTYPE, &AircraftTypeClass::IsLandable));}},
	{"category", Type_Category},
	{"cost", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).Cost));}},
	{"deploys_into", Type_Deploys_Into},
	{"deploys_to_fire", [](lua_State * lua) {return(Push_Kind_Flag<UnitTypeClass>(lua, RTTI_UNITTYPE, &UnitTypeClass::IsDeployToFire));}},
	{"flight_level", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).FlightLevel));}},
	{"height", [](lua_State * lua) {return(Push_Building_Number(lua, [](BuildingTypeClass const & type) {return(type.Height());}));}},
	{"is_agent", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsAgent));}},
	{"is_carryall", [](lua_State * lua) {return(Push_Kind_Flag<AircraftTypeClass>(lua, RTTI_AIRCRAFTTYPE, &AircraftTypeClass::IsCarryall));}},
	{"is_civilian", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsCivilian));}},
	{"is_crushable", [](lua_State * lua) {return(Push_Result(lua, Check_Self(lua).IsCrushable));}},
	{"is_cyborg", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsCyborg));}},
	{"is_engineer", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsEngineer));}},
	{"is_factory", [](lua_State * lua) {return(Push_Building_Flag(lua, [](BuildingTypeClass const & type) {return(type.Is_Factory());}));}},
	{"is_harvester", [](lua_State * lua) {return(Push_Kind_Flag<UnitTypeClass>(lua, RTTI_UNITTYPE, &UnitTypeClass::IsToHarvest));}},
	{"is_hijacker", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsVehicleThief));}},
	{"is_immune", [](lua_State * lua) {return(Push_Result(lua, Check_Self(lua).IsImmune));}},
	{"is_jumpjet", [](lua_State * lua) {return(Push_Kind_Flag<InfantryTypeClass>(lua, RTTI_INFANTRYTYPE, &InfantryTypeClass::IsJumpJet));}},
	{"is_naval", [](lua_State * lua) {return(Push_Kind_Flag<UnitTypeClass>(lua, RTTI_UNITTYPE, &UnitTypeClass::IsNaval));}},
	{"is_radar", [](lua_State * lua) {return(Push_Building_Flag(lua, [](BuildingTypeClass const & type) {return(type.IsRadar);}));}},
	{"is_refinery", [](lua_State * lua) {return(Push_Building_Flag(lua, [](BuildingTypeClass const & type) {return(type.IsRefinery);}));}},
	{"is_selectable", [](lua_State * lua) {return(Push_Result(lua, Check_Self(lua).IsSelectable));}},
	{"is_target", [](lua_State * lua) {return(Push_Result(lua, Check_Self(lua).IsLegalTarget));}},
	{"is_wall", [](lua_State * lua) {return(Push_Building_Flag(lua, [](BuildingTypeClass const & type) {return(type.IsWall);}));}},
	{"kind", Type_Kind},
	{"max_health", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxStrength));}},
	{"name", Type_Name},
	{"passengers", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).MaxPassengers));}},
	{"power", [](lua_State * lua) {return(Push_Building_Number(lua, [](BuildingTypeClass const & type) {return(type.Power);}));}},
	{"power_drain", [](lua_State * lua) {return(Push_Building_Number(lua, [](BuildingTypeClass const & type) {return(type.Drain);}));}},
	{"sight", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).SightRange));}},
	{"speed", [](lua_State * lua) {return(Push_Number(lua, int(Check_Self(lua).MaxSpeed)));}},
	{"tech_level", [](lua_State * lua) {return(Push_Number(lua, Check_Self(lua).Level));}},
	{"upgrades", [](lua_State * lua) {return(Push_Building_Number(lua, [](BuildingTypeClass const & type) {return(type.Upgrades);}));}},
	{"width", [](lua_State * lua) {return(Push_Building_Number(lua, [](BuildingTypeClass const & type) {return(type.Width());}));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"country", House_Country},
	{nullptr, nullptr},
};

constexpr luaL_Reg COUNTRY_METHODS[] = {
	{"can_build", Country_Can_Build},
	{nullptr, nullptr},
};

constexpr luaL_Reg COUNTRY_FIELDS[] = {
	{"armor", [](lua_State * lua) {return(Push_Percent(lua, Check_Country(lua).ArmorBias));}},
	{"build_time", [](lua_State * lua) {return(Push_Percent(lua, Check_Country(lua).BuildSpeedBias));}},
	{"cost", [](lua_State * lua) {return(Push_Percent(lua, Check_Country(lua).CostBias));}},
	{"firepower", [](lua_State * lua) {return(Push_Percent(lua, Check_Country(lua).FirepowerBias));}},
	{"full_name", Country_Full_Name},
	{"name", Country_Name},
	{"side", Country_Side},
	{nullptr, nullptr},
};

constexpr luaL_Reg SIDE_METHODS[] = {
	{nullptr, nullptr},
};

constexpr luaL_Reg SIDE_FIELDS[] = {
	{"crew", [](lua_State * lua) {return(Push_Side_Type(lua, Check_Side(lua).Crew));}},
	{"engineer", [](lua_State * lua) {return(Push_Side_Type(lua, Check_Side(lua).Engineer));}},
	{"hunter_seeker", [](lua_State * lua) {return(Push_Side_Type(lua, Check_Side(lua).HunterSeeker));}},
	{"name", Side_Name},
	{"power_plant", [](lua_State * lua) {return(Push_Side_Type(lua, Check_Side(lua).RegularPowerPlant));}},
	{"technician", [](lua_State * lua) {return(Push_Side_Type(lua, Check_Side(lua).Technician));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg WEAPON_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).Name()));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg WEAPON_FIELDS[] = {
	{"burst", [](lua_State * lua) {return(Push_Number(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).Burst));}},
	{"damage", Weapon_Damage},
	{"hits_air", [](lua_State * lua) {return(Push_Projectile_Flag(lua, &BulletTypeClass::IsAntiAircraft));}},
	{"hits_ground", [](lua_State * lua) {return(Push_Projectile_Flag(lua, &BulletTypeClass::IsAntiGround));}},
	{"is_laser", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).IsLaser));}},
	{"is_railgun", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).IsRailgun));}},
	{"is_sonic", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).IsSonic));}},
	{"is_suicide", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WEAPON_TYPE, Weapons).IsSuicide));}},
	{"minimum_range", [](lua_State * lua) {return(Push_Number(lua, int(Check_Entry(lua, WEAPON_TYPE, Weapons).MinimumRange)));}},
	{"name", Weapon_Name},
	{"projectile", Weapon_Projectile},
	{"projectile_speed", [](lua_State * lua) {return(Push_Number(lua, int(Check_Entry(lua, WEAPON_TYPE, Weapons).MaxSpeed)));}},
	{"range", Weapon_Range},
	{"reload", Weapon_Reload},
	{"warhead", Weapon_Warhead},
	{nullptr, nullptr},
};

constexpr luaL_Reg SUPER_METHODS[] = {
	{nullptr, nullptr},
};

constexpr luaL_Reg SUPER_FIELDS[] = {
	{"kind", Super_Kind},
	{"name", Super_Name},
	{"needs_power", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, SUPER_CLASS, SuperWeaponTypes).IsPowered));}},
	{"recharge_time", [](lua_State * lua) {return(Push_Number(lua, Check_Entry(lua, SUPER_CLASS, SuperWeaponTypes).RechargeTime));}},
	{nullptr, nullptr},
};

// The general settings that the whole match uses.
constexpr luaL_Reg GENERAL_FIELDS[] = {
	{"atom_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->AtomDamage)));}},
	{"condition_red", [](lua_State * lua) {return(Push_Percent(lua, Rule->ConditionRed));}},
	{"condition_yellow", [](lua_State * lua) {return(Push_Percent(lua, Rule->ConditionYellow));}},
	{"crate_maximum", [](lua_State * lua) {return(Push_Number(lua, int(Rule->CrateMaximum)));}},
	{"crate_minimum", [](lua_State * lua) {return(Push_Number(lua, int(Rule->CrateMinimum)));}},
	{"crate_money", [](lua_State * lua) {return(Push_Number(lua, int(Rule->SoloCrateMoney)));}},
	{"crew_escape", [](lua_State * lua) {return(Push_Percent(lua, Rule->CrewEscape));}},
	{"gravity", [](lua_State * lua) {return(Push_Number(lua, int(Rule->Gravity)));}},
	{"ion_cannon_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->IonCannonDamage)));}},
	{"lightning_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->LightningDamage)));}},
	{"maximum_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->MaxDamage)));}},
	{"minimum_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->MinDamage)));}},
	{"queue_limit", [](lua_State * lua) {return(Push_Number(lua, int(Rule->MaximumQueuedObjects)));}},
	{"refund", [](lua_State * lua) {return(Push_Percent(lua, Rule->RefundPercent));}},
	{"repair_cost", [](lua_State * lua) {return(Push_Percent(lua, Rule->RepairPercent));}},
	{"tiberium_explosion_damage", [](lua_State * lua) {return(Push_Number(lua, int(Rule->TiberiumExplosionDamage)));}},
	{"veteran_armor", [](lua_State * lua) {return(Push_Percent(lua, Rule->VeteranArmor));}},
	{"veteran_combat", [](lua_State * lua) {return(Push_Percent(lua, Rule->VeteranCombat));}},
	{"veteran_sight", [](lua_State * lua) {return(Push_Percent(lua, Rule->VeteranSight));}},
	{"veteran_speed", [](lua_State * lua) {return(Push_Percent(lua, Rule->VeteranSpeed));}},
	{nullptr, nullptr},
};

constexpr luaL_Reg WARHEAD_METHODS[] = {
	{"ini", [](lua_State * lua) {return(Push_Rules_Key(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).Name()));}},
	{"percent_against", Warhead_Percent_Against},
	{nullptr, nullptr},
};

constexpr luaL_Reg WARHEAD_FIELDS[] = {
	{"destroys_tiberium", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).IsTiberiumDestroyer));}},
	{"destroys_walls", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).IsWallDestroyer));}},
	{"hits_allies", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).IsAffectsAllies));}},
	{"is_emp", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).IsEMEffect));}},
	{"is_fire", [](lua_State * lua) {return(Push_Result(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).IsFire));}},
	{"name", Warhead_Name},
	{"spread", [](lua_State * lua) {return(Push_Number(lua, Check_Entry(lua, WARHEAD_TYPE, Warheads).SpreadFactor));}},
	{nullptr, nullptr},
};

}


void Add_Rules_Types(lua_State * lua)
{
	Script::Create_Handle_Type(lua, TYPE_TYPE, TYPE_METHODS, TYPE_FIELDS);
	Script::Create_Handle_Type(lua, COUNTRY_TYPE, COUNTRY_METHODS, COUNTRY_FIELDS);
	Script::Create_Handle_Type(lua, SIDE_TYPE, SIDE_METHODS, SIDE_FIELDS);
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
	Script::Create_Handle_Type(lua, WEAPON_TYPE, WEAPON_METHODS, WEAPON_FIELDS);
	Script::Create_Handle_Type(lua, WARHEAD_TYPE, WARHEAD_METHODS, WARHEAD_FIELDS);
	Script::Create_Handle_Type(lua, SUPER_CLASS, SUPER_METHODS, SUPER_FIELDS);
	Script::Create_Handle_Type(lua, GENERAL_TYPE, SUPER_METHODS, GENERAL_FIELDS);
}


void Add_Rules_Functions(lua_State * lua)
{
	luaL_newlib(lua, RULES_FUNCTIONS);
	Script::Push_Handle(lua, GENERAL_TYPE, 0);
	lua_setfield(lua, -2, "general");
	lua_setfield(lua, -2, "rules");
}

}
