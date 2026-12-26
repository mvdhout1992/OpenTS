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
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "empulse.h"
#include "globals.h"
#include "house.h"
#include "mouse.h"
#include "revent.h"
#include "voc.h"
#include "vox.h"

#include "vox.hh"

#include <iterator>

namespace LuaApi
{

namespace {

constexpr int MAX_EMP_RADIUS = 32;
constexpr int MAX_EMP_FRAMES = 100000;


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
	{"animation", World_Animation},
	{"emp", World_Emp},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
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
}


void Add_Effect_Functions(lua_State * lua)
{
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
}

}
