/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for trees, veins, tunnels and marks on the ground, for the settings of the
// match, and for what the rules say about things that are not units, buildings or weapons.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "_rules.h"
#include "_theater.h"
#include "bullettype.h"
#include "campaign.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "isotype.h"
#include "overtype.h"
#include "ptype.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "smudge.h"
#include "smudtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "theater.h"
#include "tiberium.h"
#include "tube.h"
#include "vanim.h"
#include "vanimtype.h"
#include "vein.h"
#include "wave.h"

#include "wave.hh"

#include <vector>

namespace LuaApi
{

namespace {

constexpr char const * TERRAIN_TYPE = "terrain";
constexpr int MAX_TERRAIN_RADIUS = 64;


void Set_Text(lua_State * lua, char const * name, char const * text)
{
	lua_pushstring(lua, text);
	lua_setfield(lua, -2, name);
}


void Set_Number(lua_State * lua, char const * name, int value)
{
	lua_pushinteger(lua, value);
	lua_setfield(lua, -2, name);
}


void Set_Flag(lua_State * lua, char const * name, bool value)
{
	lua_pushboolean(lua, value);
	lua_setfield(lua, -2, name);
}


template<class T>
T * Find_Named(lua_State * lua, DynamicVectorClass<T *> const & types, char const * name)
{
	Script::Charge(lua, 20 + types.Count() / 8);
	for (int index = 0; index < types.Count(); index++) {
		if (types[index] != nullptr && stricmp(types[index]->Name(), name) == 0) {
			return(types[index]);
		}
	}
	return(nullptr);
}


Coord Ground_Coord(Cell const & cell)
{
	Coord coord(cell);
	coord.Z = Map.Get_Height_GL(coord);
	return(coord);
}


// ---- Trees and other terrain objects ----

TerrainClass * Find_Terrain(lua_State * lua, int id)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5 + Terrains.Count() / 8);
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass * const terrain = Terrains[index];
		if (terrain != nullptr && terrain->Fetch_ID() == id && terrain->IsActive && !terrain->IsInLimbo && terrain->Strength > 0) {
			return(terrain);
		}
	}
	return(nullptr);
}


TerrainClass * Check_Terrain(lua_State * lua)
{
	int const id = Script::Handle_ID(lua, 1, TERRAIN_TYPE);
	TerrainClass * const terrain = Find_Terrain(lua, id);
	if (terrain == nullptr) {
		luaL_error(lua, "terrain object %d is gone; check :is_valid() first", id);
	}
	return(terrain);
}


int World_Terrain_Near(lua_State * lua)
{
	Cell const center = Check_Cell(lua, 1);
	int const radius = Check_Range(lua, 2, 0, MAX_TERRAIN_RADIUS);
	Script::Charge(lua, 20 + Terrains.Count() / 4);
	std::vector<int> ids;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass const * const terrain = Terrains[index];
		if (terrain == nullptr || !terrain->IsActive || terrain->IsInLimbo || terrain->Strength <= 0) {
			continue;
		}
		Cell const cell = terrain->Get_Coord().As_Cell();
		int const x = cell.X - center.X;
		int const y = cell.Y - center.Y;
		if (x * x + y * y <= radius * radius) {
			ids.push_back(terrain->Fetch_ID());
		}
	}
	return(Script::Push_Handles(lua, TERRAIN_TYPE, std::move(ids)));
}


int World_Terrain(lua_State * lua)
{
	int const id = Script::Check_Int(lua, 1);
	if (Find_Terrain(lua, id) == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, TERRAIN_TYPE, id);
	}
	return(1);
}


int Terrain_Is_Valid(lua_State * lua)
{
	return(Push_Result(lua, Find_Terrain(lua, Script::Handle_ID(lua, 1, TERRAIN_TYPE)) != nullptr));
}


int Terrain_Type(lua_State * lua)
{
	lua_pushstring(lua, Check_Terrain(lua)->Class->Name());
	return(1);
}


int Terrain_Cell(lua_State * lua)
{
	Push_Cell(lua, Check_Terrain(lua)->Get_Coord().As_Cell());
	return(1);
}


int Terrain_Burn(lua_State * lua)
{
	TerrainClass * const terrain = Check_Terrain(lua);
	Begin_Change(lua, "burn_terrain", {terrain->Fetch_ID()});
	return(Push_Result(lua, terrain->Catch_Fire()));
}


int Terrain_Destroy(lua_State * lua)
{
	TerrainClass * const terrain = Check_Terrain(lua);
	Begin_Change(lua, "destroy_terrain", {terrain->Fetch_ID()});
	bool const isallowed = !terrain->Class->IsImmune;
	if (isallowed) {
		terrain->Start_To_Crumble();
	}
	return(Push_Result(lua, isallowed));
}


// ---- Veins ----

int World_Veinholes(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 20);
	lua_newtable(lua);
	int count = 0;
	for (int index = 0; index < VeinholeMonsterClass::VeinholeMonsters.Count(); index++) {
		VeinholeMonsterClass const * const monster = VeinholeMonsterClass::VeinholeMonsters[index];
		if (monster->IsDead) {
			continue;
		}
		lua_newtable(lua);
		Push_Cell(lua, monster->CellID);
		lua_setfield(lua, -2, "cell");
		Set_Number(lua, "veins", monster->VeinCount);
		Set_Number(lua, "health", monster->Strength);
		lua_rawseti(lua, -2, ++count);
	}
	return(1);
}


int Change_Veins(lua_State * lua, bool isgrowing)
{
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, isgrowing ? "grow_veins" : "shrink_veins", 0, cell);
	VeinholeMonsterClass * const monster = VeinholeMonsterClass::Get_Monster_At(cell);
	if (monster == nullptr || monster->IsDead) {
		return(Push_Result(lua, false));
	}
	if (isgrowing) {
		monster->Grow();
	} else {
		monster->Shrink();
	}
	return(Push_Result(lua, true));
}


// ---- Ground ----

int Cell_Tunnel_Exit(lua_State * lua)
{
	TubeClass const * const tube = Map[Check_Cell(lua, 1)].Get_Tunnel();
	if (tube == nullptr || !Is_On_Map(Script::CellType{tube->Exit.X, tube->Exit.Y})) {
		lua_pushnil(lua);
	} else {
		Push_Cell(lua, tube->Exit);
	}
	return(1);
}


int Cell_Tile(lua_State * lua)
{
	int const type = Map[Check_Cell(lua, 1)].ITType;
	if (type < 0 || type >= IsometricTileTypes.Count()) {
		lua_pushnil(lua);
		return(1);
	}
	IsometricTileTypeClass const & tile = *IsometricTileTypes[type];
	lua_newtable(lua);
	Set_Number(lua, "id", type);
	Set_Text(lua, "name", tile.Name());
	Set_Flag(lua, "allows_burrowing", tile.IsAllowBurrowing);
	Set_Flag(lua, "allows_tiberium", tile.IsAllowTiberium);
	return(1);
}


int World_Smudge(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Cell const cell = Check_Cell(lua, 2);
	SmudgeTypeClass const * const type = Find_Named(lua, SmudgeTypes, name.c_str());
	if (type == nullptr) {
		return(luaL_error(lua, "the rules have no smudge named '%s'", name.c_str()));
	}
	Begin_Change(lua, "smudge", type->Fetch_Heap_ID(), cell);
	new SmudgeClass(type, Coord(cell));
	return(0);
}


int World_Debris(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Cell const cell = Check_Cell(lua, 2);
	VoxelAnimTypeClass const * const type = Find_Named(lua, VoxelAnimTypes, name.c_str());
	if (type == nullptr) {
		return(luaL_error(lua, "the rules have no debris named '%s'", name.c_str()));
	}
	if (type->MaxXYVel < 1.0 || type->MaxZVel < type->MinZVel || type->MaxAngularVelocity < type->MinAngularVelocity) {
		return(luaL_error(lua, "the speeds of debris '%s' in the rules are not usable", name.c_str()));
	}
	Begin_Change(lua, "debris", type->Fetch_Heap_ID(), cell);
	new VoxelAnimClass(type, Ground_Coord(cell));
	return(0);
}


// The distortion that a laser leaves in the air. It does no damage.
int World_Wave(lua_State * lua)
{
	Cell const from = Check_Cell(lua, 1);
	Cell const to = Check_Cell(lua, 2);
	bool const isbig = lua_toboolean(lua, 3) != 0;
	luaL_argcheck(lua, from != to, 2, "the cells must differ");
	Begin_Change(lua, "wave", isbig, from);
	new WaveClass(Ground_Coord(from), Ground_Coord(to), nullptr, isbig ? WAVE_BIG_LASER : WAVE_LASER, nullptr);
	return(0);
}


int World_Theater(lua_State * lua)
{
	Script::Check_Running(lua);
	if (Scen->Theater < 0 || Scen->Theater >= Theaters.Count()) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, Theaters[Scen->Theater]->Name());
	}
	return(1);
}


// ---- The match ----

int Game_Settings(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 20);
	SpecialClass const & special = Scen->Special;
	lua_newtable(lua);
	Set_Flag(lua, "fog_of_war", special.IsFogOfWar);
	Set_Flag(lua, "shroud_grows", special.IsShadowGrow);
	Set_Flag(lua, "tiberium_grows", special.IsTGrowth);
	Set_Flag(lua, "tiberium_spreads", special.IsTSpread);
	Set_Flag(lua, "harvester_truce", special.IsHarvesterImmune);
	Set_Flag(lua, "bridges_destroyable", special.IsDestroyBridges);
	Set_Flag(lua, "meteorites", special.IsTiberiumMeteorites);
	Set_Flag(lua, "ion_storms", special.IsIonStorms);
	Set_Flag(lua, "visceroids", special.IsVisceroid);
	Set_Flag(lua, "alliances_fixed", special.IsAllianceFixed);
	Set_Flag(lua, "bases", Session.Type == GAME_NORMAL || Session.Options.Bases);
	return(1);
}


int Game_Campaign(lua_State * lua)
{
	Script::Check_Running(lua);
	if (Session.Type != GAME_NORMAL || Scen->Campaign < 0 || Scen->Campaign >= Campaigns.Count()) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, Campaigns[Scen->Campaign]->IniName);
	}
	return(1);
}


// 0 is the fastest setting.
int Game_Speed(lua_State * lua)
{
	Script::Check_Running(lua);
	lua_pushinteger(lua, Session.Options.GameSpeed);
	return(1);
}


// ---- Rules ----

// Each function returns a table with what the rules say, or nil for an unknown name.
int Rules_Tiberium(lua_State * lua)
{
	TiberiumClass const * const type = Find_Named(lua, Tiberiums, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "value", type->CreditValue);
	Set_Number(lua, "power", type->Power);
	Set_Number(lua, "growth_delay", type->GrowthDelay);
	Set_Number(lua, "spread_delay", type->SpreadDelay);
	Set_Number(lua, "maximum", type->FrameCount);
	return(1);
}


int Rules_Overlay(lua_State * lua)
{
	OverlayTypeClass const * const type = Find_Named(lua, OverlayTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Flag(lua, "is_wall", type->IsWall);
	Set_Flag(lua, "is_crate", type->IsCrate);
	Set_Flag(lua, "is_tiberium", type->IsTiberium);
	Set_Flag(lua, "is_veins", type->IsVeins);
	Set_Flag(lua, "is_rock", type->IsARock);
	Set_Flag(lua, "is_explosive", type->IsExplosive);
	return(1);
}


int Rules_Terrain(lua_State * lua)
{
	TerrainTypeClass const * const type = Find_Named(lua, TerrainTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "max_health", type->MaxStrength);
	Set_Flag(lua, "is_flammable", type->IsFlammable);
	Set_Flag(lua, "is_immune", type->IsImmune);
	Set_Flag(lua, "spawns_tiberium", type->IsTiberiumSpawn);
	Set_Flag(lua, "is_veinhole", type->IsVeinhole);
	return(1);
}


int Rules_Smudge(lua_State * lua)
{
	SmudgeTypeClass const * const type = Find_Named(lua, SmudgeTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "width", type->Width);
	Set_Number(lua, "height", type->Height);
	Set_Flag(lua, "is_crater", type->IsCrater);
	Set_Flag(lua, "is_scorch", type->IsScorch);
	return(1);
}


int Rules_Debris(lua_State * lua)
{
	VoxelAnimTypeClass const * const type = Find_Named(lua, VoxelAnimTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "duration", type->Duration);
	Set_Number(lua, "damage", type->Damage);
	Set_Number(lua, "damage_radius", type->DamageRadius);
	Set_Flag(lua, "is_meteor", type->IsMeteor);
	return(1);
}


int Rules_Particle(lua_State * lua)
{
	ParticleTypeClass const * const type = Find_Named(lua, ParticleTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "damage", type->Damage);
	Set_Number(lua, "radius", type->Radius);
	Set_Number(lua, "wind_effect", type->WindEffect);
	return(1);
}


int Rules_Projectile(lua_State * lua)
{
	BulletTypeClass const * const type = Find_Named(lua, BulletTypes, luaL_checkstring(lua, 1));
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "turn_rate", type->ROT);
	Set_Number(lua, "cluster", type->Cluster);
	Set_Flag(lua, "hits_air", type->IsAntiAircraft);
	Set_Flag(lua, "hits_ground", type->IsAntiGround);
	Set_Flag(lua, "is_homing", type->ROT > 0);
	Set_Flag(lua, "is_arcing", type->IsArcing);
	Set_Flag(lua, "is_invisible", type->IsInvisible);
	Set_Flag(lua, "is_inaccurate", type->IsInaccurate);
	return(1);
}


// The shares of each crate content. A content's chance is its part of the total.
int Rules_Crates(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::Charge(lua, CRATE_COUNT * 2);
	lua_newtable(lua);
	for (int index = CRATE_FIRST; index < CRATE_COUNT; index++) {
		Set_Number(lua, CrateNames[index], Rule->CratePowerups[index].Shares);
	}
	return(1);
}


int Rules_Production_Categories(lua_State * lua)
{
	Script::Check_Running(lua);
	lua_newtable(lua);
	for (int index = 0; index < Rule->ProductionCategories.Count(); index++) {
		std::string_view const name = Rule->ProductionCategories.Name(ProdCategoryType(index));
		lua_pushlstring(lua, name.data(), name.size());
		lua_rawseti(lua, -2, index + 1);
	}
	return(1);
}


constexpr luaL_Reg TERRAIN_METHODS[] = {
	{"burn", Terrain_Burn},
	{"cell", Terrain_Cell},
	{"destroy", Terrain_Destroy},
	{"is_valid", Terrain_Is_Valid},
	{"type", Terrain_Type},
	{nullptr, nullptr},
};

constexpr luaL_Reg CELL_METHODS[] = {
	{"tile", Cell_Tile},
	{"tunnel_exit", Cell_Tunnel_Exit},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"debris", World_Debris},
	{"grow_veins", [](lua_State * lua) {return(Change_Veins(lua, true));}},
	{"shrink_veins", [](lua_State * lua) {return(Change_Veins(lua, false));}},
	{"smudge", World_Smudge},
	{"terrain", World_Terrain},
	{"terrain_near", World_Terrain_Near},
	{"theater", World_Theater},
	{"veinholes", World_Veinholes},
	{"wave", World_Wave},
	{nullptr, nullptr},
};

constexpr luaL_Reg GAME_FUNCTIONS[] = {
	{"campaign", Game_Campaign},
	{"settings", Game_Settings},
	{"speed", Game_Speed},
	{nullptr, nullptr},
};

constexpr luaL_Reg RULES_FUNCTIONS[] = {
	{"crates", Rules_Crates},
	{"debris", Rules_Debris},
	{"overlay", Rules_Overlay},
	{"particle", Rules_Particle},
	{"production_categories", Rules_Production_Categories},
	{"projectile", Rules_Projectile},
	{"smudge", Rules_Smudge},
	{"terrain", Rules_Terrain},
	{"tiberium", Rules_Tiberium},
	{nullptr, nullptr},
};

}


void Add_World_Types(lua_State * lua)
{
	Script::Create_Handle_Type(lua, TERRAIN_TYPE, TERRAIN_METHODS);
	Script::Add_Methods(lua, Script::CELL_TYPE, CELL_METHODS);
}


void Add_World_Functions(lua_State * lua)
{
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
	Add_To_Global(lua, "game", GAME_FUNCTIONS);
	Add_To_Global(lua, "rules", RULES_FUNCTIONS);
}

}
