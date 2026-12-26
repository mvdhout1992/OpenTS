/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for map triggers, tags, variables, the mission timer and reinforcements.

#include "always.h"

#include "luaapi.h"

#include "_map.h"
#include "_weapon.h"
#include "animtype.h"
#include "builtype.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "mission.h"
#include "mouse.h"
#include "movie.h"
#include "object.h"
#include "psystype.h"
#include "reinf.h"
#include "revent.h"
#include "scenario.h"
#include "spawnhouse.h"
#include "suprtype.h"
#include "taction.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "theme.h"
#include "trigger.h"
#include "trigtype.h"
#include "vanimtype.h"
#include "voc.h"
#include "vox.h"
#include "weapon.h"

#include "meteor.hh"
#include "mission.hh"
#include "need.hh"
#include "quarry.hh"
#include "scrspeed.hh"
#include "taction.hh"
#include "talk.hh"
#include "vox.hh"

#include <climits>
#include <optional>

namespace LuaApi
{

namespace {

constexpr char const * TRIGGER_TYPE = "trigger";


// Maps show the given name in the editor, and files use the code in front of it.
template<class T>
T * Find_Named(DynamicVectorClass<T *> const & types, char const * name)
{
	for (int index = 0; index < types.Count(); index++) {
		if (stricmp(types[index]->Name(), name) == 0) {
			return(types[index]);
		}
	}
	for (int index = 0; index < types.Count(); index++) {
		if (stricmp(types[index]->Full_Name(), name) == 0) {
			return(types[index]);
		}
	}
	return(nullptr);
}


template<class T>
T * Check_Named(lua_State * lua, DynamicVectorClass<T *> const & types, std::string const & name, char const * kind)
{
	Script::Charge(lua, 20 + types.Count() / 4);
	T * const type = Find_Named(types, name.c_str());
	if (type == nullptr) {
		luaL_error(lua, "there is no %s named '%s'", kind, name.c_str());
	}
	return(type);
}


// ---- Triggers ----

TriggerTypeClass * Check_Trigger(lua_State * lua, int index)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5 + Triggers.Count() / 4);
	int const id = Script::Handle_ID(lua, index, TRIGGER_TYPE);
	if (id < 0 || id >= TriggerTypes.Count()) {
		luaL_error(lua, "trigger %d no longer exists", id);
	}
	return(TriggerTypes[id]);
}


int Game_Trigger(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	Script::Check_Running(lua);
	Script::Charge(lua, 20 + TriggerTypes.Count() / 4);
	TriggerTypeClass const * const type = Find_Named(TriggerTypes, name.c_str());
	if (type == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, TRIGGER_TYPE, TriggerTypes.ID(const_cast<TriggerTypeClass *>(type)));
	}
	return(1);
}


int Trigger_Name(lua_State * lua)
{
	lua_pushstring(lua, Check_Trigger(lua, 1)->Full_Name());
	return(1);
}


int Trigger_Code(lua_State * lua)
{
	lua_pushstring(lua, Check_Trigger(lua, 1)->Name());
	return(1);
}


int Trigger_Is_Enabled(lua_State * lua)
{
	TriggerTypeClass const * const type = Check_Trigger(lua, 1);
	bool isenabled = false;
	for (int index = 0; index < Triggers.Count(); index++) {
		TriggerClass const * const trigger = Triggers[index];
		isenabled = isenabled || (trigger->Class == type && trigger->Is_Enabled() && !trigger->Is_Marked_To_Delete());
	}
	return(Push_Result(lua, isenabled));
}


int Trigger_Switch(lua_State * lua, bool ison)
{
	TriggerTypeClass const * const type = Check_Trigger(lua, 1);
	Begin_Change(lua, ison ? "enable_trigger" : "disable_trigger", {type->HeapID});
	bool isfound = false;
	for (int index = 0; index < Triggers.Count(); index++) {
		if (Triggers[index]->Class == type) {
			Triggers[index]->Set_Enabled(ison);
			isfound = true;
		}
	}
	return(Push_Result(lua, isfound));
}


int Trigger_Enable(lua_State * lua)
{
	return(Trigger_Switch(lua, true));
}


int Trigger_Disable(lua_State * lua)
{
	return(Trigger_Switch(lua, false));
}


// Runs the trigger's actions without waiting for its events.
int Trigger_Fire(lua_State * lua)
{
	TriggerTypeClass const * const type = Check_Trigger(lua, 1);
	Begin_Change(lua, "fire_trigger", {type->HeapID});
	bool isfired = false;
	for (int index = 0; index < Triggers.Count(); index++) {
		if (Triggers[index]->Class == type && Triggers[index]->Spring(nullptr, CELL_NONE)) {
			isfired = true;
		}
	}
	return(Push_Result(lua, isfired));
}


// ---- Tags ----

TagClass * Tag_From_Type(TagTypeClass * type)
{
	TagClass * const tag = Find_Or_Make(type);
	return(tag != nullptr && !tag->Is_Marked_To_Delete() ? tag : nullptr);
}


int Object_Tag(lua_State * lua)
{
	TagClass const * const tag = Check_Techno(lua, 1)->Tag;
	if (tag == nullptr || tag->Class == nullptr) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, tag->Class->Full_Name());
	}
	return(1);
}


// Without a name, takes the tag off. Returns false when the tag has already run and is gone.
int Object_Set_Tag(lua_State * lua)
{
	bool const isremoving = lua_isnoneornil(lua, 2);
	std::string const name = isremoving ? "" : luaL_checkstring(lua, 2);
	TechnoClass * const techno = Check_Techno(lua, 1);
	Begin_Change(lua, "set_tag", techno->Fetch_ID(), name);
	if (isremoving) {
		techno->Attach_Tag(nullptr);
		return(Push_Result(lua, true));
	}
	TagClass * const tag = Tag_From_Type(Check_Named(lua, TagTypes, name, "tag"));
	return(Push_Result(lua, tag != nullptr && techno->Attach_Tag(tag)));
}


int Cell_Set_Tag(lua_State * lua)
{
	bool const isremoving = lua_isnoneornil(lua, 2);
	std::string const name = isremoving ? "" : luaL_checkstring(lua, 2);
	Cell const cell = Check_Cell(lua, 1);
	Begin_Change(lua, "set_cell_tag", 0, name + " " + Script::Cell_Text(Script::CellType{cell.X, cell.Y}));
	TagClass * const tag = isremoving ? nullptr : Tag_From_Type(Check_Named(lua, TagTypes, name, "tag"));
	if (tag != nullptr || isremoving) {
		Map[cell].Attach_Tag(tag);
	}
	return(Push_Result(lua, tag != nullptr || isremoving));
}


// ---- Trigger actions ----

struct ActionOptionsType
{
	std::optional<std::string> Text;
	std::optional<int> Number;
	std::optional<double> Decimal;
	std::optional<int> Waypoint;
	std::string Team;
	std::string Trigger;
	std::string Tag;
	int House = -1;
	int Extra[4] = {};
	std::string Building;
};


std::string Text_Option(lua_State * lua, char const * name)
{
	std::string text;
	if (lua_getfield(lua, 3, name) != LUA_TNIL) {
		text = luaL_checkstring(lua, -1);
	}
	lua_pop(lua, 1);
	return(text);
}


ActionOptionsType Read_Options(lua_State * lua)
{
	ActionOptionsType options;
	if (lua_isnoneornil(lua, 3)) {
		return(options);
	}
	luaL_checktype(lua, 3, LUA_TTABLE);

	int const type = lua_getfield(lua, 3, "value");
	if (type == LUA_TSTRING) {
		options.Text = lua_tostring(lua, -1);
	} else if (type == LUA_TBOOLEAN) {
		options.Number = lua_toboolean(lua, -1);
	} else if (type != LUA_TNIL) {
		options.Decimal = luaL_checknumber(lua, -1);
		if (lua_isinteger(lua, -1)) {
			options.Number = Script::Check_Int(lua, -1);
		}
	}
	lua_pop(lua, 1);

	if (lua_getfield(lua, 3, "waypoint") != LUA_TNIL) {
		options.Waypoint = Script::Check_Int(lua, -1);
	}
	lua_pop(lua, 1);
	if (lua_getfield(lua, 3, "house") != LUA_TNIL) {
		options.House = Script::Handle_ID(lua, -1, Script::HOUSE_TYPE);
	}
	lua_pop(lua, 1);

	options.Team = Text_Option(lua, "team");
	options.Trigger = Text_Option(lua, "trigger");
	options.Tag = Text_Option(lua, "tag");
	options.Building = Text_Option(lua, "building");

	char const * const names[] = {"p3", "p4", "p5", "p6"};
	for (int index = 0; index < 4; index++) {
		if (lua_getfield(lua, 3, names[index]) != LUA_TNIL) {
			options.Extra[index] = Script::Check_Int(lua, -1);
		}
		lua_pop(lua, 1);
	}
	return(options);
}


bool Needs_Attached_Object(TActionType action)
{
	switch (action) {
		case TACTION_CHANGE_HOUSE:
		case TACTION_CHANGE_SPOTLIGHT_BEHAVIOR:
		case TACTION_DELETE_OBJECT:
		case TACTION_DESTROY_OBJECT:
		case TACTION_GO_BERZERK:
		case TACTION_MAKE_ELITE:
		case TACTION_SELL_ATTACHED:
		case TACTION_SET_GROUP_ID:
		case TACTION_TURN_OFF_ATTACHED:
		case TACTION_TURN_ON_ATTACHED:
		case TACTION_WAKEUP_SELF:
			return(true);

		default:
			return(false);
	}
}


// These draw or wait in the middle of a frame, or replace the map's limits.
bool Is_Refused(TActionType action)
{
	switch (action) {
		case TACTION_PLAY_MOVIE:
		case TACTION_RESIZE_PLAYER_VIEW:
		case TACTION_ZOOM_IN:
		case TACTION_ZOOM_OUT:
			return(true);

		default:
			return(false);
	}
}


int Check_Waypoint(lua_State * lua, std::optional<int> waypoint)
{
	if (!waypoint.has_value()) {
		luaL_error(lua, "this action needs a waypoint, such as { waypoint = 5 }");
	}
	if (!Scen->Is_Valid_Waypoint(*waypoint)) {
		luaL_error(lua, "the map has no waypoint %d", *waypoint);
	}
	return(*waypoint);
}


int Check_Value(lua_State * lua, ActionOptionsType const & options, int low, int high)
{
	if (!options.Number.has_value()) {
		luaL_error(lua, "this action needs a number in value");
	}
	if (*options.Number < low || *options.Number > high) {
		luaL_error(lua, "value %d is out of range; use %d to %d", *options.Number, low, high);
	}
	return(*options.Number);
}


template<class T>
int Check_Type_Value(lua_State * lua, ActionOptionsType const & options, DynamicVectorClass<T *> const & types, char const * kind)
{
	if (options.Text.has_value()) {
		return(types.ID(Check_Named(lua, types, *options.Text, kind)));
	}
	return(Check_Value(lua, options, 0, types.Count() - 1));
}


// An action names a house by its country. Two players can have the same country, and the
// engine then takes the first, so such a house is named by its start position.
HousesType Check_Country(lua_State * lua, HouseClass const * house)
{
	if (House_From_HousesType(house->Class->House) == house) {
		return(house->Class->House);
	}
	if (house->SpawnWaypoint >= 0) {
		HousesType const spawn = Spawn_House_Type(house->SpawnWaypoint);
		if (House_From_HousesType(spawn) == house) {
			return(spawn);
		}
	}
	luaL_error(lua, "house %d can't be named in a trigger action, because another house has the same country", house->HeapID);
	return(HOUSE_NONE);
}


// Fills in what the action reads, after checking it, because the engine does not. Returns
// false when this machine has no such voice, song or movie. That must not raise an error,
// because another machine may have it.
bool Fill_Action(lua_State * lua, TActionClass & action, ActionOptionsType const & options)
{
	switch (Action_Needs(action.Action)) {
		case NEED_HOUSE_AND_CREDITS:
		case NEED_HOUSE:
		case NEED_STRUCTURE_PLACEMENT: {
			HouseClass const * const house = Find_House(options.House);
			if (house == nullptr) {
				luaL_error(lua, "this action needs a house, such as { house = other }");
			}
			action.Data.House = Check_Country(lua, house);
			if (action.Action == TACTION_CREATE_BUILDING_AT) {
				action.TriggerRect.X = BuildingTypes.ID(Check_Named(lua, BuildingTypes, options.Building, "building"));
				action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			}
			return(true);
		}

		case NEED_TEAM:
		case NEED_TEAM_AND_LOCATION:
		case NEED_TEAM_AND_TIME:
			action.Team = Check_Team_Type(lua, options.Team.c_str());
			if (action.Action == TACTION_REINFORCEMENTS_SPECIAL) {
				action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			}
			if (action.Action == TACTION_FLASH_TEAM) {
				action.Data.Value = Check_Value(lua, options, 0, 10000);
			}
			if (action.Action == TACTION_TALK_BUBBLE) {
				action.Data.Value = Check_Value(lua, options, TALK_NONE, TALK_EXCLAMATION);
			}
			return(true);

		case NEED_TRIGGER:
			action.Trigger = Check_Named(lua, TriggerTypes, options.Trigger, "trigger");
			return(true);

		case NEED_TAG:
			action.Tag = Check_Named(lua, TagTypes, options.Tag, "tag");
			return(true);

		case NEED_WAYPOINT:
			// Some of these read the waypoint from one field and some from the other.
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = action.EffectLocation;
			if ((action.Action == TACTION_MULTI_MISSILE && WeaponTypeClass::From_Name("MultiLauncher") == WEAPON_NONE)
					|| (action.Action == TACTION_CHEM_MISSILE && WeaponTypeClass::From_Name("ChemLauncher") == WEAPON_NONE)) {
				luaL_error(lua, "the rules have no weapon for this missile");
			}
			return(true);

		case NEED_ANIM_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Type_Value(lua, options, AnimTypes, "animation");
			return(true);

		case NEED_WEAPON_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Type_Value(lua, options, Weapons, "weapon");
			if (Weapons[action.Data.Value]->WarheadPtr == nullptr) {
				luaL_error(lua, "this weapon has no warhead");
			}
			return(true);

		case NEED_PARTICLE_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Type_Value(lua, options, ParticleSystemTypes, "particle system");
			return(true);

		case NEED_METEOR_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Type_Value(lua, options, VoxelAnimTypes, "voxel animation");
			return(true);

		case NEED_SHOWER_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Value(lua, options, SHOWER_FIRST, SHOWER_COUNT - 1);
			if (AnimTypeClass::From_Name("METLARGE") == ANIM_NONE || AnimTypeClass::From_Name("METSMALL") == ANIM_NONE) {
				luaL_error(lua, "the rules have no meteor animations");
			}
			return(true);

		case NEED_EVENT_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Value(lua, options, RADAREVENT_FIRST, RADAREVENT_COUNT - 1);
			return(true);

		case NEED_SPEED_AND_LOCATION:
			action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			action.Data.Value = Check_Value(lua, options, SCROLL_SPEED_0, SCROLL_SPEED_COUNT - 1);
			return(true);

		case NEED_SPECIAL:
			action.Data.Value = Check_Type_Value(lua, options, SuperWeaponTypes, "superweapon");
			return(true);

		case NEED_QUARRY:
			action.Data.Value = Check_Value(lua, options, QUARRY_NONE, QUARRY_COUNT - 1);
			return(true);

		case NEED_MISSION: {
			MissionType const mission = options.Text.has_value() ? MissionClass::Mission_From_Name(options.Text->c_str())
				: MissionType(Check_Value(lua, options, MISSION_FIRST, MISSION_COUNT - 1));
			if (mission == MISSION_NONE) {
				luaL_error(lua, "there is no mission named '%s'", options.Text->c_str());
			}
			action.Data.Value = mission;
			return(true);
		}

		case NEED_BOOL:
			action.Data.Value = 0;
			action.Data.Bool = Check_Value(lua, options, 0, 1) != 0;
			return(true);

		case NEED_GLOBAL:
			action.Data.Value = Check_Value(lua, options, 0, SCEN_GLOBAL_COUNT - 1);
			return(true);

		case NEED_LOCAL:
			action.Data.Value = Check_Value(lua, options, 0, SCEN_LOCAL_COUNT - 1);
			return(true);

		case NEED_NUMBER:
			// The timer actions multiply the number by the frames in a second.
			action.Data.Value = Check_Value(lua, options, -1, 1000000);
			return(true);

		case NEED_FLOAT:
			if (!options.Decimal.has_value() || !(*options.Decimal >= 0.0 && *options.Decimal <= 1000.0)) {
				luaL_error(lua, "this action needs a number from 0 to 1000 in value");
			}
			action.Data.Float = float(*options.Decimal);
			return(true);

		case NEED_SOUND:
		case NEED_SOUND_AND_LOCATION: {
			if (action.Action == TACTION_PLAY_SOUND_AT) {
				action.EffectLocation = Check_Waypoint(lua, options.Waypoint);
			}
			VocType const sound = options.Text.has_value() ? VocClass::From_Name(options.Text->c_str()) : VocType(Check_Value(lua, options, 0, INT_MAX));
			action.Data.Sound = sound;

			// The random sound draws a shared random number, so it runs even without the sound.
			return(true);
		}

		case NEED_SPEECH: {
			VoxType const voice = options.Text.has_value() ? Speech_From_Name(options.Text->c_str()) : VoxType(Check_Value(lua, options, VOX_FIRST, VOX_COUNT - 1));
			action.Data.Speech = voice;
			return(voice != VOX_NONE);
		}

		case NEED_THEME: {
			ThemeType const song = options.Text.has_value() ? Theme.From_Name(options.Text->c_str()) : ThemeType(Check_Value(lua, options, 0, INT_MAX));
			action.Data.Theme = song;
			return(song != THEME_NONE && song < Theme.Max_Themes());
		}

		case NEED_MOVIE: {
			int movie = -1;
			for (int index = 0; index < Movies.Count() && options.Text.has_value(); index++) {
				if (stricmp(Movies[index], options.Text->c_str()) == 0) {
					movie = index;
				}
			}
			if (!options.Text.has_value()) {
				movie = Check_Value(lua, options, 0, INT_MAX);
			}
			action.Data.Value = movie;
			return(movie >= 0 && movie < Movies.Count());
		}

		default:
			return(true);
	}
}


/// <summary>
/// Runs one of the actions that map triggers have, by its number in the map editor. Raises a
/// Lua error when the action needs something that the options lack.
/// </summary>
int House_Run_Action(lua_State * lua)
{
	int const number = Check_Range(lua, 2, TACTION_FIRST + 1, TACTION_COUNT - 1);
	ActionOptionsType const options = Read_Options(lua);
	HouseClass * const house = Check_House(lua, 1);
	TActionType const type = TActionType(number);
	if (Needs_Attached_Object(type)) {
		return(luaL_error(lua, "action %d works on the objects that its trigger is attached to; use the object's own functions", number));
	}
	if (Is_Refused(type)) {
		return(luaL_error(lua, "action %d can't be run from a script", number));
	}

	Begin_Change(lua, "run_action", house->HeapID, std::to_string(number) + " " + options.Text.value_or(""));

	// The action is in the engine's list of actions until it goes out of scope.
	TActionClass action;
	action.Action = type;
	action.TriggerRect = Rect(options.Extra[0], options.Extra[1], options.Extra[2], options.Extra[3]);
	if (Fill_Action(lua, action, options)) {
		action(house, nullptr, nullptr, CELL_NONE);
	}
	return(0);
}


// ---- Variables, the mission timer and light ----

int Check_Variable(lua_State * lua, bool isglobal)
{
	Script::Check_Running(lua);
	if (lua_type(lua, 1) != LUA_TSTRING) {
		return(Check_Range(lua, 1, 0, (isglobal ? SCEN_GLOBAL_COUNT : SCEN_LOCAL_COUNT) - 1));
	}
	Script::Charge(lua, 20);
	char const * const name = lua_tostring(lua, 1);
	int const index = isglobal ? Scen->Global_From_Name(name) : Scen->Local_From_Name(name);
	if (index < 0) {
		luaL_error(lua, "the map has no %s variable named '%s'", isglobal ? "global" : "local", name);
	}
	return(index);
}


int Read_Variable(lua_State * lua, bool isglobal)
{
	int const index = Check_Variable(lua, isglobal);
	bool value = false;
	if (isglobal) {
		Scen->Fetch_Global_Value(index, value);
	} else {
		Scen->Fetch_Local_Value(index, value);
	}
	return(Push_Result(lua, value));
}


int Write_Variable(lua_State * lua, bool isglobal)
{
	luaL_checktype(lua, 2, LUA_TBOOLEAN);
	bool const value = lua_toboolean(lua, 2) != 0;
	int const index = Check_Variable(lua, isglobal);
	Begin_Change(lua, isglobal ? "set_global" : "set_local", {index, value});
	if (isglobal) {
		Scen->Set_Global_To(index, value);
	} else {
		Scen->Set_Local_To(index, value);
	}
	return(0);
}


int Game_Get_Global(lua_State * lua) {return(Read_Variable(lua, true));}
int Game_Get_Local(lua_State * lua) {return(Read_Variable(lua, false));}
int Game_Set_Global(lua_State * lua) {return(Write_Variable(lua, true));}
int Game_Set_Local(lua_State * lua) {return(Write_Variable(lua, false));}


int Game_Mission_Timer(lua_State * lua)
{
	Script::Check_Running(lua);
	if (Scen->MissionTimer.Is_Active()) {
		lua_pushinteger(lua, int(Scen->MissionTimer));
	} else {
		lua_pushnil(lua);
	}
	return(1);
}


int Game_Start_Mission_Timer(lua_State * lua)
{
	int const frames = Check_Range(lua, 1, 1, 10000000);
	Begin_Change(lua, "start_mission_timer", {frames});
	Scen->MissionTimer = frames;
	Scen->MissionTimer.Start();
	Map.Redraw_Tab();
	return(0);
}


int Game_Stop_Mission_Timer(lua_State * lua)
{
	Begin_Change(lua, "stop_mission_timer");
	if (Scen->MissionTimer.Is_Active()) {
		Scen->MissionTimer.Stop();
		Map.Redraw_Tab();
	}
	return(0);
}


int World_Light(lua_State * lua)
{
	Script::Check_Running(lua);
	lua_pushinteger(lua, Scen->AmbientLight);
	return(1);
}


// During an ion storm the new level applies when the storm ends.
int World_Set_Light(lua_State * lua)
{
	int const level = Check_Range(lua, 1, 0, 200);
	Begin_Change(lua, "set_light", {level});
	TActionClass action;
	action.Action = TACTION_SET_AMBIENT_LIGHT;
	action.Data.Value = level;
	action(nullptr, nullptr, nullptr, CELL_NONE);
	return(0);
}


int Game_Set_Free_Radar(lua_State * lua)
{
	luaL_checktype(lua, 1, LUA_TBOOLEAN);
	bool const ison = lua_toboolean(lua, 1) != 0;
	Begin_Change(lua, "set_free_radar", {ison});
	Scen->IsFreeRadar = ison;
	for (int index = 0; index < Houses.Count(); index++) {
		Houses[index]->RecalcRadar = true;
	}
	return(0);
}


// ---- Reinforcements ----

// The team type decides the owner. Without a waypoint, its own origin applies.
int World_Reinforce(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 1);
	int const waypoint = lua_isnoneornil(lua, 2) ? -1 : Script::Check_Int(lua, 2);
	Script::Check_Running(lua);
	TeamTypeClass const * const type = Check_Team_Type(lua, name.c_str());
	if (type->House == nullptr) {
		return(luaL_error(lua, "team type '%s' has no owner in this match", name.c_str()));
	}
	if (waypoint != -1) {
		Check_Waypoint(lua, waypoint);
	}
	Begin_Change(lua, "reinforce", waypoint, name);
	return(Push_Result(lua, Do_Reinforcements(type, waypoint)));
}


constexpr luaL_Reg TRIGGER_METHODS[] = {
	{"disable", Trigger_Disable},
	{"enable", Trigger_Enable},
	{"fire", Trigger_Fire},
	{"is_enabled", Trigger_Is_Enabled},
	{nullptr, nullptr},
};

constexpr luaL_Reg TRIGGER_FIELDS[] = {
	{"code", Trigger_Code},
	{"name", Trigger_Name},
	{nullptr, nullptr},
};

constexpr luaL_Reg OBJECT_METHODS[] = {
	{"set_tag", Object_Set_Tag},
	{"tag", Object_Tag},
	{nullptr, nullptr},
};

constexpr luaL_Reg CELL_METHODS[] = {
	{"set_tag", Cell_Set_Tag},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"run_action", House_Run_Action},
	{nullptr, nullptr},
};

constexpr luaL_Reg GAME_FUNCTIONS[] = {
	{"get_global", Game_Get_Global},
	{"get_local", Game_Get_Local},
	{"mission_timer", Game_Mission_Timer},
	{"set_free_radar", Game_Set_Free_Radar},
	{"set_global", Game_Set_Global},
	{"set_local", Game_Set_Local},
	{"start_mission_timer", Game_Start_Mission_Timer},
	{"stop_mission_timer", Game_Stop_Mission_Timer},
	{"trigger", Game_Trigger},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"light", World_Light},
	{"reinforce", World_Reinforce},
	{"set_light", World_Set_Light},
	{nullptr, nullptr},
};

}


void Add_Trigger_Types(lua_State * lua)
{
	Script::Create_Handle_Type(lua, TRIGGER_TYPE, TRIGGER_METHODS, TRIGGER_FIELDS);
	Script::Add_Methods(lua, Script::OBJECT_TYPE, OBJECT_METHODS);
	Script::Add_Methods(lua, Script::CELL_TYPE, CELL_METHODS);
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
}


void Add_Trigger_Functions(lua_State * lua)
{
	Add_To_Global(lua, "game", GAME_FUNCTIONS);
	Add_To_Global(lua, "world", WORLD_FUNCTIONS);
}

}
