/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions for AI teams.

#include "always.h"

#include "luaapi.h"

#include "foot.h"
#include "globals.h"
#include "house.h"
#include "team.h"
#include "teamtype.h"

#include <vector>

namespace LuaApi
{

namespace {

TeamClass * Find_Team(lua_State * lua, int id)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 5 + Teams.Count() / 4);

	// A team that no script created has the ID -1.
	for (int index = 0; index < Teams.Count() && id >= 0; index++) {
		if (Teams[index]->Fetch_ID() == id) {
			return(Teams[index]);
		}
	}
	return(nullptr);
}


TeamClass * Check_Team(lua_State * lua, int index)
{
	int const id = Script::Handle_ID(lua, index, TEAM_TYPE);
	TeamClass * const team = Find_Team(lua, id);
	if (team == nullptr) {
		luaL_error(lua, "team %d has disbanded; check :is_valid() first", id);
	}
	return(team);
}


int House_Create_Team(lua_State * lua)
{
	std::string const name = luaL_checkstring(lua, 2);
	HouseClass * const house = Check_House(lua, 1);
	TeamTypeClass const * const type = TeamTypeClass::From_Name(name.c_str());
	if (type == nullptr) {
		return(luaL_error(lua, "there is no team type named '%s'", name.c_str()));
	}

	// The engine reads both without checking them.
	if (type->TaskForce == nullptr || type->Script == nullptr) {
		return(luaL_error(lua, "team type '%s' has no task force or no script", name.c_str()));
	}

	Begin_Change(lua, "create_team", house->HeapID, name);
	TeamClass * const team = type->Create_One_Of(house);
	if (team == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	team->Create_ID();
	Script::Push_Handle(lua, TEAM_TYPE, team->Fetch_ID());
	return(1);
}


int Game_Team(lua_State * lua)
{
	int const id = Script::Check_Int(lua, 1);
	if (Find_Team(lua, id) == nullptr) {
		lua_pushnil(lua);
	} else {
		Script::Push_Handle(lua, TEAM_TYPE, id);
	}
	return(1);
}


int Team_Is_Valid(lua_State * lua)
{
	return(Push_Result(lua, Find_Team(lua, Script::Handle_ID(lua, 1, TEAM_TYPE)) != nullptr));
}


int Team_Is_Empty(lua_State * lua)
{
	return(Push_Result(lua, Check_Team(lua, 1)->Is_Empty()));
}


int Team_Set_Target(lua_State * lua)
{
	TechnoClass * const target = Check_Techno(lua, 2);
	TeamClass * const team = Check_Team(lua, 1);
	Begin_Change(lua, "set_team_target", {team->Fetch_ID(), target->Fetch_ID()});
	if (target->IsInLimbo) {
		return(Push_Result(lua, false));
	}
	team->Assign_Mission_Target(target);
	return(Push_Result(lua, true));
}


// Returns false when the unit is busy, or when the team type has no place for its kind.
int Team_Add(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 2);
	TeamClass * const team = Check_Team(lua, 1);
	Begin_Change(lua, "add_to_team", {team->Fetch_ID(), foot->Fetch_ID()});
	return(Push_Result(lua, team->Add(foot)));
}


int Team_Remove(lua_State * lua)
{
	FootClass * const foot = Check_Foot(lua, 2);
	TeamClass * const team = Check_Team(lua, 1);
	Begin_Change(lua, "remove_from_team", {team->Fetch_ID(), foot->Fetch_ID()});
	bool const ismember = foot->Team == team;
	if (ismember) {
		team->Remove(foot);
	}
	return(Push_Result(lua, ismember));
}


int Team_Members(lua_State * lua)
{
	std::vector<int> ids;
	for (FootClass const * foot = Check_Team(lua, 1)->Get_Member(); foot != nullptr; foot = foot->Member) {
		if (Find_Object(foot->Fetch_ID()) != nullptr) {
			ids.push_back(foot->Fetch_ID());
		}
	}
	return(Script::Push_Handles(lua, Script::OBJECT_TYPE, std::move(ids)));
}


constexpr luaL_Reg HOUSE_METHODS[] = {
	{"create_team", House_Create_Team},
	{nullptr, nullptr},
};

constexpr luaL_Reg TEAM_METHODS[] = {
	{"add", Team_Add},
	{"is_empty", Team_Is_Empty},
	{"is_valid", Team_Is_Valid},
	{"members", Team_Members},
	{"remove", Team_Remove},
	{"set_target", Team_Set_Target},
	{nullptr, nullptr},
};

constexpr luaL_Reg GAME_FUNCTIONS[] = {
	{"team", Game_Team},
	{nullptr, nullptr},
};

}


void Add_Team_Types(lua_State * lua)
{
	Script::Add_Methods(lua, Script::HOUSE_TYPE, HOUSE_METHODS);
	Script::Create_Handle_Type(lua, TEAM_TYPE, TEAM_METHODS);
}


void Add_Team_Functions(lua_State * lua)
{
	Add_To_Global(lua, "game", GAME_FUNCTIONS);
}

}
