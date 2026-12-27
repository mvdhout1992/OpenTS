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

#include "aitrig.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "script.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "techtype.h"
#include "tmission.h"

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
	TeamTypeClass const * const type = Check_Team_Type(lua, name.c_str());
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


int Team_Type(lua_State * lua)
{
	lua_pushstring(lua, Check_Team(lua, 1)->Class->Name());
	return(1);
}


// Lets the team start without waiting for the members that it still misses.
int Team_Start(lua_State * lua)
{
	TeamClass * const team = Check_Team(lua, 1);
	Begin_Change(lua, "start_team", {team->Fetch_ID()});
	if (team->Is_Empty()) {
		return(Push_Result(lua, false));
	}
	team->Force_Active();
	return(Push_Result(lua, true));
}


// Sends the members to a safe place by a building of their house, and stops the team's orders.
int Team_Regroup(lua_State * lua)
{
	TeamClass * const team = Check_Team(lua, 1);
	Begin_Change(lua, "regroup", {team->Fetch_ID()});
	bool isready = !team->Is_Empty();
	for (FootClass const * foot = team->Get_Member(); foot != nullptr; foot = foot->Member) {
		isready = isready && !foot->IsInLimbo && foot->IsActive && foot->Strength > 0;
	}
	if (isready) {
		team->Regroup();
	}
	return(Push_Result(lua, isready));
}


// The team's place in the list of orders of its AI script, from 1, or nil before the first.
int Team_Step(lua_State * lua)
{
	int const line = Check_Team(lua, 1)->Script->Current_Line();
	if (line < 0) {
		lua_pushnil(lua);
	} else {
		lua_pushinteger(lua, line + 1);
	}
	return(1);
}


int Team_Set_Step(lua_State * lua)
{
	int const step = Script::Check_Int(lua, 2);
	TeamClass * const team = Check_Team(lua, 1);
	int const count = team->Script->Class_Of() != nullptr ? team->Script->Class_Of()->MissionCount : 0;
	luaL_argcheck(lua, step >= 1 && step <= count, 2, "the team's script has no such step");
	Begin_Change(lua, "set_step", {team->Fetch_ID(), step});

	// The team moves on by one line before it reads its next order.
	team->Script->Set_Line(step - 2);
	team->IsNextMission = true;
	return(0);
}


int Team_Order(lua_State * lua)
{
	TeamClass const * const team = Check_Team(lua, 1);
	int const line = team->Script->Current_Line();
	ScriptTypeClass const * const type = team->Script->Class_Of();
	int const mission = type != nullptr && line >= 0 && line < type->MissionCount ? type->MissionList[line].Mission : -1;
	if (mission < 0 || mission >= TMISSION_COUNT) {
		lua_pushnil(lua);
	} else {
		lua_pushstring(lua, TMissions[mission]);
	}
	return(1);
}


// Disbands the members of the house's teams below the priority, as when its base needs help.
int House_Pause_Teams(lua_State * lua)
{
	int const priority = Script::Check_Int(lua, 2);
	HouseClass const * const house = Check_House(lua, 1);
	Begin_Change(lua, "pause_teams", {house->HeapID, priority});
	TeamClass::Suspend_Teams(priority, house);
	return(0);
}


// ---- What the rules and the map define ----

TeamTypeClass const * Find_Team_Type(char const * name)
{
	for (int index = 0; index < TeamTypes.Count(); index++) {
		if (stricmp(TeamTypes[index]->Name(), name) == 0) {
			return(TeamTypes[index]);
		}
	}
	return(nullptr);
}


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


int Rules_Team(lua_State * lua)
{
	char const * const name = luaL_checkstring(lua, 1);
	Script::Charge(lua, 50 + TeamTypes.Count() / 8);
	TeamTypeClass const * const type = Find_Team_Type(name);
	if (type == nullptr) {
		lua_pushnil(lua);
		return(1);
	}
	lua_newtable(lua);
	Set_Text(lua, "name", type->Name());
	Set_Number(lua, "limit", type->MaxAllowed);
	Set_Number(lua, "priority", type->RecruitPriority);
	Set_Number(lua, "tech_level", type->TechLevel);
	if (type->Script != nullptr) {
		Set_Text(lua, "script", type->Script->Name());
		Set_Number(lua, "steps", type->Script->MissionCount);
	}
	lua_newtable(lua);
	if (type->TaskForce != nullptr) {
		for (int index = 0; index < type->TaskForce->ClassCount; index++) {
			EnlistedMemberClass const & member = type->TaskForce->Members[index];
			if (member.Class != nullptr) {
				Set_Number(lua, member.Class->Name(), member.Quantity);
			}
		}
	}
	lua_setfield(lua, -2, "members");
	return(1);
}


// Lists the triggers that a computer house picks its teams from. The weight says how likely
// each is, and changes when its teams do well or badly.
int Rules_AI_Triggers(lua_State * lua)
{
	Script::Check_Running(lua);
	Script::Charge(lua, 20 + AITriggerTypes.Count() * 10);
	lua_newtable(lua);
	for (int index = 0; index < AITriggerTypes.Count(); index++) {
		AITriggerTypeClass & trigger = *AITriggerTypes[index];
		lua_newtable(lua);
		Set_Text(lua, "name", trigger.Name());
		Set_Number(lua, "weight", int(trigger.Get_Current_Weight()));
		if (trigger.Get_First_TeamType() != nullptr) {
			Set_Text(lua, "team", trigger.Get_First_TeamType()->Name());
		}
		if (trigger.Get_Second_TeamType() != nullptr) {
			Set_Text(lua, "second_team", trigger.Get_Second_TeamType()->Name());
		}
		lua_rawseti(lua, -2, index + 1);
	}
	return(1);
}


constexpr luaL_Reg RULES_FUNCTIONS[] = {
	{"ai_triggers", Rules_AI_Triggers},
	{"team", Rules_Team},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"create_team", House_Create_Team},
	{"pause_teams", House_Pause_Teams},
	{nullptr, nullptr},
};

constexpr luaL_Reg TEAM_METHODS[] = {
	{"add", Team_Add},
	{"is_empty", Team_Is_Empty},
	{"is_valid", Team_Is_Valid},
	{"members", Team_Members},
	{"order", Team_Order},
	{"regroup", Team_Regroup},
	{"remove", Team_Remove},
	{"set_step", Team_Set_Step},
	{"set_target", Team_Set_Target},
	{"start", Team_Start},
	{"step", Team_Step},
	{"type", Team_Type},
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
	Add_To_Global(lua, "rules", RULES_FUNCTIONS);
}

}
