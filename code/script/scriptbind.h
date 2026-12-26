/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What HostClass::Add_Types and HostClass::Add_Functions use to give scripts more functions.
// Any function here that takes an argument index raises a Lua error when the argument is wrong.

#pragma once

#include "script/scripthost.h"

#include "lua.h"
#include "lauxlib.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Script
{
	inline constexpr char const * OBJECT_TYPE = "object";
	inline constexpr char const * HOUSE_TYPE = "house";
	inline constexpr char const * CELL_TYPE = "cell";

	int Check_Int(lua_State * lua, int index);

	// Reading a cell can run script code, because the table may have a metatable. Read cells
	// before looking up any pointer that a script could make invalid.
	CellType Check_Cell(lua_State * lua, int index);
	void Push_Cell(lua_State * lua, CellType cell);
	std::string Cell_Text(CellType cell);

	// A handle holds only an ID, so its functions must look the object up on every call.
	int Handle_ID(lua_State * lua, int index, char const * type);
	void Push_Handle(lua_State * lua, char const * type, int id);

	// Pushes a list of handles in the order of their IDs.
	int Push_Handles(lua_State * lua, char const * type, std::vector<int> ids);

	// Pushes a whole number, true for "yes" or "true", false for "no" or "false", or the text.
	void Push_Ini_Value(lua_State * lua, std::string const & value);

	// Counts work that the instruction limit does not see.
	void Charge(lua_State * lua, std::int64_t instructions);

	// Raises a Lua error while scripts load, when a saved match and a new one can differ.
	void Check_Running(lua_State * lua);

	// Records a call that changes the game. Raises a Lua error in before_damage and while
	// scripts load.
	void Begin_Change(lua_State * lua, std::string const & text);

	// The functions in fields run when a script reads the field, with the handle as argument 1.
	void Create_Handle_Type(lua_State * lua, char const * type, luaL_Reg const * methods, luaL_Reg const * fields = nullptr);

	// Adds methods to a type that exists, including CELL_TYPE.
	void Add_Methods(lua_State * lua, char const * type, luaL_Reg const * methods);
}
