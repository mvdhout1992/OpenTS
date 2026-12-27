/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Connects the Lua scripts (code/script) of a mod or a map to the game: which files run, what the game
// tells them, and what they add to saves, checksums and the out-of-sync report.
//
// A mod lists its scripts in SCRIPTS.INI, and a map can hold scripts of its own. Without either,
// every function here does nothing and the frame checksum is the one that a game without
// scripts has.

#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "crate.hh"

class BuildingClass;
class CCINIClass;
class Cell;
class FootClass;
class HouseClass;
class ObjectClass;
class SaveStreamClass;
class SuperClass;
class TechnoClass;
class TechnoTypeClass;
class TriggerClass;
class WarheadTypeClass;

namespace Script
{
	struct PanelType;
}

namespace StateHash
{
	struct Part;
}

namespace ModScript
{
	// Remembers which scripts the map asks for in its [MapScripts] section, and reads those that
	// the map holds itself.
	void Read_Map(CCINIClass const & ini);

	// Collects the Lua.* keys of the types in one rules file or map. A later file wins.
	void Read_Rules(CCINIClass const & ini);

	// Returns nullptr when the section has no key named Lua.<key>.
	std::string const * Find_Rules_Key(char const * section, char const * key);

	bool Start(std::string & error);
	void Clear(void);
	bool Serialize(SaveStreamClass & stream);

	void Run_Frame(void);

	int Before_Damage(TechnoClass const & target, TechnoClass const * source, int damage, WarheadTypeClass const * warhead);

	// Asks the scripts if the house may build the type, and shows the house's own player why not.
	// The price goes in as the normal price and comes back as the one to pay.
	bool Before_Build(HouseClass const & house, TechnoTypeClass const & type, int & price);

	// These ask the scripts if something may happen, and show the house's own player why not.
	bool Before_Capture(TechnoClass const & target, FootClass const & source);
	bool Before_Superweapon(SuperClass const & super, Cell const & cell);
	bool Before_Crate(FootClass const & object, Cell const & cell, CrateType & content);

	void Damaged(TechnoClass const & target, TechnoClass const * source, int damage);
	void Destroyed(TechnoClass const & object, TechnoClass const * source);
	void Created(TechnoClass const & object);
	void Replaced(TechnoClass const & object, TechnoClass const & replacement);
	void Captured(BuildingClass const & building, HouseClass const & oldhouse);
	void Triggered(TriggerClass const & trigger, ObjectClass const * object, Cell const & cell);
	void House_Defeated(HouseClass const & house);
	void Production_Started(TechnoClass const & object, int price);
	void Production_Finished(TechnoClass const & object);
	void Production_Cancelled(TechnoClass const & object);
	void Superweapon_Fired(SuperClass const & super, Cell const & cell);
	void Crate_Taken(FootClass const & object, char const * content, Cell const & cell);
	void Promoted(TechnoClass const & object);
	void Entered_Transport(FootClass const & object, TechnoClass const & transport);
	void Left_Transport(FootClass const & object, TechnoClass const & transport);
	void Sold(TechnoClass const & object, int price);
	void Repaired(TechnoClass const & object);
	void Alliance_Changed(HouseClass const & house, HouseClass const & other, bool isally);

	// The local machine draws what Panel returns and sends each click as a SCRIPT_CLICK event,
	// which calls Press on every machine.
	bool Press(HouseClass const & house, int number, int answer);
	Script::PanelType Panel(HouseClass const & house);

	bool Is_Running(void);
	unsigned int Checksum(void);
	void Add_Parts(std::vector<StateHash::Part> & parts);
	void Print_Report(FILE * fp);


	// The engine also records a kill when an object is captured or sold. While one of these
	// exists, a recorded kill does not reach the scripts as a destroyed object.
	class NotDestroyedClass
	{
		public:
			NotDestroyedClass(void);
			~NotDestroyedClass(void);
			NotDestroyedClass(NotDestroyedClass const &) = delete;
			NotDestroyedClass & operator = (NotDestroyedClass const &) = delete;
	};
}
