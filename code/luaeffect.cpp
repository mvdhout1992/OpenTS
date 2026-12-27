/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for animations, EMP blasts, radar pings, sounds and voices.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "_weapon.h"
#include "anim.h"
#include "animtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "combat.h"
#include "dbgprint.h"
#include "detmath.h"
#include "empulse.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "laser.h"
#include "light.h"
#include "mouse.h"
#include "ovrlight.h"
#include "partsys.h"
#include "psystype.h"
#include "revent.h"
#include "rules.h"
#include "tactical.h"
#include "techtype.h"
#include "voc.h"
#include "vox.h"
#include "warhead.h"
#include "weapon.h"

#include "vox.hh"

#include <iterator>

namespace LuaApi
{

namespace {

constexpr int MAX_EMP_RADIUS = 32;
constexpr int MAX_EMP_FRAMES = 100000;
constexpr int MAX_LASER_FRAMES = 1000;
constexpr int MAX_FLASH_SIZE = 63;
constexpr int MAX_LIGHT_RADIUS = 32;
constexpr int MAX_CAMERA_SPEED = 5;
constexpr std::size_t MAX_CAPTION = 63;
constexpr char const * LIGHT_TYPE = "light";


Coord Ground_Coord(Cell const & cell)
{
	Coord coord(cell);
	coord.Z = Map.Get_Height_GL(coord);
	if (Map[cell].IsUnderBridge || Map[cell].WasUnderBridge) {
		coord.Z += BRIDGE_LEPTON_HEIGHT;
	}
	return(coord);
}


// The animation does no damage, as with the map's own "play animation" action.
int World_Animation(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Cell const cell = Check_Cell(lua, 2);
	Script::Charge(lua, 20 + AnimTypes.Count() / 8);
	AnimType const type = AnimTypeClass::From_Name(name.c_str());
	if (type == ANIM_NONE) {
		return(luaL_error(lua, "the rules have no animation named '%s'", name.c_str()));
	}
	Begin_Change(lua, "animation", type, cell);
	AnimClass * const anim = new AnimClass(AnimTypes[type], Ground_Coord(cell));
	anim->IsInert = true;
	return(0);
}


int World_Emp(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	int const radius = Check_Range(lua, 2, 0, MAX_EMP_RADIUS);
	int const frames = Check_Range(lua, 3, 1, MAX_EMP_FRAMES);
	Begin_Change(lua, "emp", frames, cell);
	new EMPulseClass(cell, radius, frames, nullptr);
	return(0);
}


// A projectile that nobody fired, so its kills count for no house. Lasers, railguns and particle
// weapons have more than a projectile, and only the projectile appears.
int World_Fire(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Cell const from = Check_Cell(lua, 2);
	AbstractClass * target = nullptr;
	Coord goal;
	if (luaL_testudata(lua, 3, Script::OBJECT_TYPE) != nullptr) {
		TechnoClass * const techno = Check_Techno(lua, 3);
		target = techno;
		goal = techno->Target_Coord();
		luaL_argcheck(lua, !techno->IsInLimbo, 3, "the target is not on the map");
	} else {
		Cell const cell = Check_Cell(lua, 3);
		target = &Map[cell];
		goal = Ground_Coord(cell);
	}
	WeaponType const index = WeaponTypeClass::From_Name(name.c_str());
	if (index == WEAPON_NONE || Weapons[index]->Bullet == nullptr || Weapons[index]->WarheadPtr == nullptr) {
		return(luaL_error(lua, "the rules have no weapon named '%s' with a projectile and a warhead", name.c_str()));
	}
	Begin_Change(lua, "fire_weapon", index, from);

	WeaponTypeClass const & weapon = *Weapons[index];
	Coord start = Ground_Coord(from);
	start.Z += LEVEL_LEPTON_H;
	Coord const displacement = goal - start;
	int const length = std::max<int>(displacement.Length(), 2);
	int speed = std::min<int>(weapon.MaxSpeed, length / 2);
	BulletClass * const bullet = Create_Bullet(weapon.Bullet, target, nullptr, weapon.Attack, weapon.WarheadPtr, speed, weapon.ProjectileRange, weapon.IsBright);
	bullet->Limbo();
	if (weapon.Bullet->ROT > 0) {
		bullet->MaxSpeed = weapon.MaxSpeed;
		speed = 1;
	}

	DirType pitch((DirType(DIR_E) - DirType(1)).As_Int());
	bool canreach = true;
	if (weapon.Bullet->IsArcing) {
		canreach = Calculate_Projectile_Pitch(false, speed, Point2D(displacement).Length(), displacement.Z, Rule->Gravity, pitch);
	} else if (weapon.Bullet->IsVoxel) {
		pitch = 0;
	}
	TVelocity3D<double> velocity;
	velocity.Set(0.0, 0.0, 0.0);
	velocity.Set_Yaw(DirType(DetMath::atan2(double(-displacement.Y), double(displacement.X))));
	velocity.Set_Speed(double(speed));
	velocity.Set_Pitch(pitch);
	if (!canreach || !bullet->Unlimbo(start, velocity)) {
		delete bullet;
		return(Push_Result(lua, false));
	}
	return(Push_Result(lua, true));
}


int World_Laser(lua_State * lua)
{
	Cell const from = Check_Cell(lua, 1);
	Cell const to = Check_Cell(lua, 2);
	int const color = lua_isnoneornil(lua, 3) ? 0xFF0000 : Check_Range(lua, 3, 0, 0xFFFFFF);
	int const frames = lua_isnoneornil(lua, 4) ? 15 : Check_Range(lua, 4, 1, MAX_LASER_FRAMES);
	Begin_Change(lua, "laser", frames, from);
	RGBClass const inner(color >> 16, (color >> 8) & 0xFF, color & 0xFF);
	RGBClass const outer((color >> 16) / 2, ((color >> 8) & 0xFF) / 2, (color & 0xFF) / 2);
	new LaserDrawClass(Ground_Coord(from), Ground_Coord(to), 0, inner, outer, RGBClass(0, 0, 0), frames, false, true, 1.0f, 0.0f);
	return(0);
}


int World_Particles(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Cell const cell = Check_Cell(lua, 2);
	Script::Charge(lua, 20 + ParticleSystemTypes.Count() / 8);
	int type = -1;
	for (int index = 0; index < ParticleSystemTypes.Count(); index++) {
		if (stricmp(ParticleSystemTypes[index]->Name(), name.c_str()) == 0) {
			type = index;
		}
	}
	if (type < 0) {
		return(luaL_error(lua, "the rules have no particle system named '%s'", name.c_str()));
	}
	Begin_Change(lua, "particles", type, cell);
	new ParticleSystemClass(ParticleSystemTypes[type], Ground_Coord(cell), nullptr);
	return(0);
}


int World_Flash(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	int const size = lua_isnoneornil(lua, 2) ? MAX_FLASH_SIZE : Check_Range(lua, 2, 1, MAX_FLASH_SIZE);
	Begin_Change(lua, "flash", size, cell);
	new SpotLightClass(Ground_Coord(cell), size);
	return(0);
}


// Drops one new unit in a pod. Returns nil when it cannot land there.
int World_Drop_Pod(lua_State * lua)
{
	luaL_checktype(lua, 2, LUA_TTABLE);
	lua_getfield(lua, 2, "cell");
	Cell const cell = Check_Cell(lua, lua_gettop(lua));
	lua_getfield(lua, 2, "house");
	TechnoTypeClass const * const type = Check_Type(lua, 1);
	HouseClass * const house = Check_House(lua, lua_gettop(lua));
	Begin_Change(lua, "drop_pod", house->HeapID, cell);
	if (type->Fetch_RTTI() != RTTI_INFANTRYTYPE && type->Fetch_RTTI() != RTTI_UNITTYPE) {
		return(luaL_error(lua, "%s can't land in a drop pod", type->Name()));
	}
	FootClass * const foot = static_cast<FootClass *>(type->Create_One_Of(house));
	if (foot == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	if (foot->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
		foot->Link_DropPod();
		foot->PositionCoord = Coord(cell);
		foot->Assign_Destination(&Map[cell]);
		foot->Locomotion->Move_To(Coord(cell));
	}
	if (foot->IsInLimbo) {
		foot->Delete_Me();
		lua_pushnil(lua);
		return(1);
	}
	foot->Look();
	foot->Assign_Mission(MISSION_GUARD);
	foot->Commence();
	Push_Techno(lua, foot);
	return(1);
}


// ---- Lights ----

LightSourceClass * Find_Light(lua_State * lua, int id)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5 + LightSources.Count() / 4);

	// The light of a building has the ID -1.
	for (int index = 0; index < LightSources.Count() && id >= 0; index++) {
		if (LightSources[index]->Fetch_ID() == id) {
			return(LightSources[index]);
		}
	}
	return(nullptr);
}


// Brightness and colors are percentages, as in the light settings of a building.
int Read_Percent(lua_State * lua, char const * name, int normal)
{
	int const percent = lua_getfield(lua, 2, name) == LUA_TNIL ? normal : Check_Range(lua, lua_gettop(lua), -200, 200);
	lua_pop(lua, 1);
	return(percent * 10);
}


int World_Add_Light(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 1);
	luaL_checktype(lua, 2, LUA_TTABLE);
	lua_getfield(lua, 2, "radius");
	int const radius = Check_Range(lua, lua_gettop(lua), 1, MAX_LIGHT_RADIUS);
	int const brightness = Read_Percent(lua, "brightness", 20);
	int const red = Read_Percent(lua, "red", 0);
	int const green = Read_Percent(lua, "green", 0);
	int const blue = Read_Percent(lua, "blue", 0);
	Begin_Change(lua, "add_light", radius, cell);
	LightSourceClass * const light = new LightSourceClass(Ground_Coord(cell), radius * CELL_LEPTON, brightness, red, green, blue);
	light->Create_ID();
	light->Enable();
	Script::Push_Handle(lua, LIGHT_TYPE, light->Fetch_ID());
	return(1);
}


int World_Light_Source(lua_State * lua)
{
	int const id = Script::Check_Int(lua, 1);
	if (Find_Light(lua, id) == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, LIGHT_TYPE, id);
	}
	return(1);
}


int Light_Is_Valid(lua_State * lua)
{
	return(Push_Result(lua, Find_Light(lua, Script::Handle_ID(lua, 1, LIGHT_TYPE)) != nullptr));
}


int Light_Remove(lua_State * lua)
{
	int const id = Script::Handle_ID(lua, 1, LIGHT_TYPE);
	Begin_Change(lua, "remove_light", {id});
	LightSourceClass * const light = Find_Light(lua, id);
	delete light;
	return(Push_Result(lua, light != nullptr));
}


constexpr luaL_Reg LIGHT_METHODS[] = {
	{"is_valid", Light_Is_Valid},
	{"remove", Light_Remove},
	{nullptr, nullptr},
};


// ---- For one player only ----

// Every machine runs these, but only the house's own player hears or sees the result. A sound
// that one machine lacks must not raise an error there, because the others would continue.

int House_Radar_Ping(lua_State * lua)
{
	static constexpr char const * NAMES[] = {"combat", "noncombat", "dropzone", "base_attacked", "harvester_attacked", "enemy_sensed", nullptr};
	static_assert(std::size(NAMES) == RADAREVENT_COUNT + 1);
	Cell const cell = Check_Cell(lua, 2);
	int const event = luaL_checkoption(lua, 3, "noncombat", NAMES);
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "radar_ping", house->HeapID, cell);
	if (house == PlayerPtr) {
		Submit_Radar_Event(RadarEventType(event), cell);
	}
	return(0);
}


int House_Play_Sound(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 2);
	bool const hascell = !lua_isnoneornil(lua, 3);
	Cell const cell = hascell ? Check_Cell(lua, 3) : CELL_NONE;
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "play_sound", house->HeapID, name);
	if (house != PlayerPtr) {
		return(0);
	}
	VocType const sound = VocClass::From_Name(name.c_str());
	if (sound == VOC_NONE) {
		DebugString("Lua: there is no sound named '%s'\n", name.c_str());
	} else if (hascell) {
		Sound_Effect(sound, Ground_Coord(cell));
	} else {
		Sound_Effect(sound);
	}
	return(0);
}


// Moves the player's view. A speed of 1 is slow and 5 is fast.
int House_Center_View(lua_State * lua)
{
	Cell const cell = Check_Cell(lua, 2);
	int const speed = lua_isnoneornil(lua, 3) ? 4 : Check_Range(lua, 3, 1, MAX_CAMERA_SPEED);
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "center_view", house->HeapID, cell);
	if (house == PlayerPtr && TacticalMap != nullptr) {
		TacticalMap->Setup_Trigger_Scroll(Ground_Coord(cell), speed - 1);
	}
	return(0);
}


// The text stays in the middle of the screen until the next call. Without a text, it goes away.
int House_Caption(lua_State * lua)
{
	std::string const text = lua_isnoneornil(lua, 2) ? "" : luaL_checkstring(lua, 2);
	luaL_argcheck(lua, text.size() <= MAX_CAPTION, 2, "the caption must be at most 63 bytes long");
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "caption", house->HeapID, text);
	if (house == PlayerPtr && TacticalMap != nullptr) {
		TacticalMap->Set_Caption_Text(text);
	}
	return(0);
}


// Without an object, the view stops following.
int House_Follow(lua_State * lua)
{
	TechnoClass * const techno = lua_isnoneornil(lua, 2) ? nullptr : Check_Techno(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "follow", {house->HeapID, techno != nullptr ? techno->Fetch_ID() : 0});
	if (house == PlayerPtr) {
		Map.Set_To_Follow(techno);
	}
	return(0);
}


int House_Speak(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "speak", house->HeapID, name);
	if (house != PlayerPtr) {
		return(0);
	}
	VoxType const voice = Speech_From_Name(name.c_str());
	if (voice == VOX_NONE) {
		DebugString("Lua: there is no voice named '%s'\n", name.c_str());
	} else {
		Speak(voice);
	}
	return(0);
}


constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"add_light", World_Add_Light},
	{"animation", World_Animation},
	{"drop_pod", World_Drop_Pod},
	{"emp", World_Emp},
	{"fire", World_Fire},
	{"flash", World_Flash},
	{"laser", World_Laser},
	{"light_source", World_Light_Source},
	{"particles", World_Particles},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"caption", House_Caption},
	{"center_view", House_Center_View},
	{"follow", House_Follow},
	{"play_sound", House_Play_Sound},
	{"radar_ping", House_Radar_Ping},
	{"speak", House_Speak},
	{nullptr, nullptr},
};

}


VoxType Speech_From_Name(char const * name)
{
	for (int voice = VOX_FIRST; voice < VOX_COUNT; voice++) {
		char const * const text = Speech_Name(VoxType(voice));
		if (text != nullptr && stricmp(text, name) == 0) {
			return(VoxType(voice));
		}
	}
	return(VOX_NONE);
}


void Add_Effect_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
	Script::Create_Handle_Type(lua, LIGHT_TYPE, LIGHT_METHODS);
}


void Add_Effect_Functions(lua_State * lua)
{
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
}

}
