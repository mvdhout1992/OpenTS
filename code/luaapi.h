/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The script functions that call the engine directly. Every Check function either returns
// something that exists or raises a Lua error, and every Push function turns a null pointer
// into nil, so a wrapper built from them never uses a null pointer.
//
// Read cells and tables of options before calling a Check function that returns a pointer.
// Reading a table can run script code, and that code can delete the object.

#pragma once

#include "script/scriptbind.h"

#include "vox.hh"

#include <initializer_list>
#include <string>

class AbstractClass;
class BuildingClass;
class Cell;
class FootClass;
class HouseClass;
class TeamTypeClass;
class TechnoClass;
class TechnoTypeClass;

namespace LuaApi
{
	inline constexpr char const * FACTORY_TYPE = "factory";
	inline constexpr char const * SUPER_TYPE = "superweapon";
	inline constexpr char const * TEAM_TYPE = "team";
	inline constexpr char const * TYPE_TYPE = "type";

	// Returns nullptr when the object is dead or the house does not exist.
	TechnoClass * Find_Object(int id);
	HouseClass * Find_House(int id);
	TechnoTypeClass const * Find_Type(char const * name);

	bool Is_On_Map(Script::CellType cell);

	HouseClass * Check_House(lua_State * lua, int index);
	TechnoClass * Check_Techno(lua_State * lua, int index);
	FootClass * Check_Foot(lua_State * lua, int index);
	BuildingClass * Check_Building(lua_State * lua, int index);
	Cell Check_Cell(lua_State * lua, int index);

	// Accepts an INI name or a type from rules.type.
	TechnoTypeClass const * Check_Type(lua_State * lua, int index);

	int Check_Range(lua_State * lua, int index, int low, int high);

	// Raises a Lua error when the engine could not use the team type.
	TeamTypeClass * Check_Team_Type(lua_State * lua, char const * name);

	// Returns VOX_NONE when there is no such voice.
	VoxType Speech_From_Name(char const * name);

	void Push_House(lua_State * lua, HouseClass const * house);
	void Push_Techno(lua_State * lua, TechnoClass const * techno);
	void Push_Cell(lua_State * lua, Cell const & cell);

	// Pushes an object or a cell, and nil for anything else that a unit can aim at.
	void Push_Target(lua_State * lua, AbstractClass const * target);
	void Push_Type(lua_State * lua, TechnoTypeClass const * type);

	// Pushes a bonus such as 1.5 as a whole percentage.
	int Push_Percent(lua_State * lua, double bias);
	int Push_Result(lua_State * lua, bool result);

	// Records the call for the out-of-sync report before it changes the game.
	void Begin_Change(lua_State * lua, char const * name, std::initializer_list<int> values = {});
	void Begin_Change(lua_State * lua, char const * name, int id, Cell const & cell);
	void Begin_Change(lua_State * lua, char const * name, int id, std::string const & text);

	// Add functions to the table with this name in the globals on top of the stack.
	void Add_To_Global(lua_State * lua, char const * name, luaL_Reg const * functions);

	void Add_Building_Types(lua_State * lua);
	void Add_Cell_Types(lua_State * lua);
	void Add_Effect_Types(lua_State * lua);
	void Add_House_Types(lua_State * lua);
	void Add_Rules_Types(lua_State * lua);
	void Add_Super_Types(lua_State * lua);
	void Add_Team_Types(lua_State * lua);
	void Add_Trigger_Types(lua_State * lua);
	void Add_Unit_Types(lua_State * lua);
	void Add_World_Types(lua_State * lua);

	void Add_Cell_Functions(lua_State * lua);
	void Add_Effect_Functions(lua_State * lua);
	void Add_House_Functions(lua_State * lua);
	void Add_Rules_Functions(lua_State * lua);
	void Add_Super_Functions(lua_State * lua);
	void Add_Team_Functions(lua_State * lua);
	void Add_Trigger_Functions(lua_State * lua);
	void Add_World_Functions(lua_State * lua);
}
