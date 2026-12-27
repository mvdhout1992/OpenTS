/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the script runtime asks of the game. The game implements it with engine objects, and
// tests/script implements it with a small stand-in.

#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

struct lua_State;

namespace Script
{
	struct CellType
	{
		int X = 0;
		int Y = 0;
	};

	// An order can have no target, an object, or a cell.
	struct ObjectType {int ID = 0;};
	struct HouseType {int ID = 0;};
	using TargetType = std::variant<std::monostate, ObjectType, CellType>;


	// Every answer must be the same on every machine in the match, so none may depend on the
	// local player, the display, the clock or a memory address.
	class HostClass
	{
		public:
			virtual ~HostClass(void) = default;

			virtual int Frame(void) const = 0;
			virtual int Random(int low, int high) = 0;
			virtual void Log(std::string const & text) = 0;

			// The runtime calls the other object functions only while this returns true.
			virtual bool Is_Object(int id) const = 0;
			virtual std::string Object_Type(int id) const = 0;
			virtual int Object_House(int id) const = 0;
			virtual CellType Object_Cell(int id) const = 0;
			virtual int Object_Health(int id) const = 0;
			virtual void Set_Object_Health(int id, int health) = 0;
			virtual void Destroy_Object(int id) = 0;

			// Return false when the mission name is unknown or the object cannot take orders.
			virtual bool Order_Object(int id, std::string const & mission, TargetType const & target) = 0;

			// Returns the new object's ID, or 0 when nothing could be placed there.
			virtual int Spawn(std::string const & type, int house, CellType cell) = 0;

			// The runtime sorts the result, so it may come in any order.
			virtual std::vector<int> Objects_Near(CellType cell, int radius) const = 0;

			// Every unit on the ground of the map, without aircraft in flight and passengers.
			struct UnitType {int ID = 0; int House = 0; CellType Cell;};
			virtual std::vector<UnitType> Units(void) const = 0;

			virtual std::vector<int> Houses(void) const = 0;
			virtual int House_Credits(int id) const = 0;
			virtual void Add_House_Credits(int id, int amount) = 0;
			virtual bool Is_House_Human(int id) const = 0;
			virtual bool Is_House_Defeated(int id) const = 0;
			virtual bool Is_House_Low_Power(int id) const = 0;

			// Every machine makes this call, and only the house's own player sees the text.
			virtual void Message_House(int id, std::string const & text) = 0;

			// Add functions through scriptbind.h. Add_Types runs once, and Add_Functions runs for
			// each script with the script's table of globals on top of the stack.
			virtual void Add_Types(lua_State *) {}
			virtual void Add_Functions(lua_State *) {}
	};
}
