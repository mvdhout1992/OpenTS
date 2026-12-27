/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "modscript.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "_weapon.h"
#include "aircraft.h"
#include "building.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "luaapi.h"
#include "mouse.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "statehash.h"
#include "super.h"
#include "suprtype.h"
#include "target.h"
#include "team.h"
#include "unit.h"
#include "techtype.h"
#include "trigger.h"
#include "trigtype.h"
#include "warhead.h"
#include "weapon.h"

#include "house.hh"
#include "mission.hh"
#include "radio.hh"

#include "script/scriptmap.h"
#include "script/scriptruntime.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <map>
#include <memory>
#include <utility>

namespace ModScript
{

namespace {

constexpr char const * LIST_FILE = "SCRIPTS.INI";
constexpr char const * ALWAYS_SECTION = "Scripts";
constexpr char const * MAP_SECTION = "MapScripts";
constexpr int MAX_RULES_TEXTS = 1000000;

using LuaApi::Find_House;
using LuaApi::Find_Object;
using LuaApi::Is_On_Map;

int NotDestroyedCount = 0;


Script::CellType To_Cell(Cell const & cell)
{
	return(Script::CellType{cell.X, cell.Y});
}


class GameHostClass : public Script::HostClass
{
	public:
		int Frame(void) const override {return(::Frame);}
		int Random(int low, int high) override {return(Scen->RandomNumber(low, high));}
		void Log(std::string const & text) override {DebugString("Lua: %s\n", text.c_str());}

		bool Is_Object(int id) const override {return(Find_Object(id) != nullptr);}
		std::string Object_Type(int id) const override {return(Find_Object(id)->TClass->Name());}
		int Object_House(int id) const override {return(Find_Object(id)->House->HeapID);}
		Script::CellType Object_Cell(int id) const override {return(To_Cell(Find_Object(id)->Get_Coord().As_Cell()));}
		int Object_Health(int id) const override {return(Find_Object(id)->Strength);}
		void Set_Object_Health(int id, int health) override;
		void Destroy_Object(int id) override;
		bool Order_Object(int id, std::string const & mission, Script::TargetType const & target) override;
		int Spawn(std::string const & type, int house, Script::CellType cell) override;
		std::vector<int> Objects_Near(Script::CellType cell, int radius) const override;

		std::vector<UnitType> Units(void) const override;
		std::vector<int> Houses(void) const override;
		int House_Credits(int id) const override;
		void Add_House_Credits(int id, int amount) override;
		bool Is_House_Human(int id) const override;
		bool Is_House_Defeated(int id) const override;
		bool Is_House_Low_Power(int id) const override;
		void Message_House(int id, std::string const & text) override;

		void Add_Types(lua_State * lua) override;
		void Add_Functions(lua_State * lua) override;
};


void GameHostClass::Set_Object_Health(int id, int health)
{
	TechnoClass * const techno = Find_Object(id);
	techno->Strength = std::min(health, int(techno->Class_Of()->MaxStrength));
	techno->Mark(MARK_CHANGE);
}


// Forced damage, so that no before_damage handler can keep the object alive.
void GameHostClass::Destroy_Object(int id)
{
	TechnoClass * const techno = Find_Object(id);
	int damage = techno->Strength;
	techno->Take_Damage(damage, 0, Rule->C4Warhead, nullptr, true);
}


bool GameHostClass::Order_Object(int id, std::string const & name, Script::TargetType const & target)
{
	TechnoClass * const techno = Find_Object(id);
	MissionType const mission = MissionClass::Mission_From_Name(name.c_str());
	if (mission == MISSION_NONE || (!Mission_Is_Player_Order(mission) && mission != MISSION_HUNT) || techno->IsInLimbo) {
		return(false);
	}

	AbstractClass * abstract = nullptr;
	if (Script::ObjectType const * const object = std::get_if<Script::ObjectType>(&target)) {
		TechnoClass * const other = Find_Object(object->ID);
		if (other == nullptr || other->IsInLimbo) {
			return(false);
		}
		abstract = other;
	} else if (Script::CellType const * const cell = std::get_if<Script::CellType>(&target)) {
		if (!Is_On_Map(*cell)) {
			return(false);
		}
		abstract = &Map[Cell(cell->X, cell->Y)];
	}

	// The same steps that a player's order takes before it gives the mission.
	if (!techno->IsTethered) {
		techno->Transmit_Message(RADIO_OVER_OUT);
	}
	if (techno->Is_Foot()) {
		FootClass * const foot = static_cast<FootClass *>(techno);
		if (foot->Team != nullptr) {
			foot->Team->Remove(foot);
		}
	}

	techno->Assign_Mission(mission);
	techno->Assign_Target(mission == MISSION_ATTACK ? abstract : nullptr);
	techno->Assign_Destination(mission == MISSION_ATTACK ? nullptr : abstract);
	return(true);
}


int GameHostClass::Spawn(std::string const & name, int house, Script::CellType cell)
{
	HouseClass * const owner = Find_House(house);
	ObjectTypeClass const * const type = ObjectTypeClass::From_Name(name.c_str());
	if (owner == nullptr || type == nullptr || !Is_On_Map(cell)) {
		return(0);
	}
	switch (type->RTTI) {
		case RTTI_AIRCRAFTTYPE:
		case RTTI_BUILDINGTYPE:
		case RTTI_INFANTRYTYPE:
		case RTTI_UNITTYPE:
			break;

		default:
			return(0);
	}

	TechnoClass * const techno = static_cast<TechnoClass *>(type->Create_One_Of(owner));
	if (techno == nullptr) {
		return(0);
	}
	if (techno->RTTI == RTTI_BUILDING) {
		techno->Assign_Mission(MISSION_CONSTRUCTION);
	}
	if (!techno->Unlimbo(Map[Cell(cell.X, cell.Y)].Cell_Coord())) {
		delete techno;
		return(0);
	}
	if (!techno->IsActive) {
		return(0);
	}
	if (techno->RTTI == RTTI_BUILDING) {
		BuildingClass * const building = static_cast<BuildingClass *>(techno);
		building->Revealed(owner);
		building->IsReadyToCommence = true;
	}
	return(techno->Fetch_ID());
}


template<class T>
void Add_Near(std::vector<int> & found, DynamicVectorClass<T *> const & objects, Script::CellType center, int radius)
{
	for (int index = 0; index < objects.Count(); index++) {
		T const * const object = objects[index];
		if (object == nullptr || !object->IsActive || object->IsInLimbo || object->Strength <= 0) {
			continue;
		}
		Cell const cell = object->Get_Coord().As_Cell();
		int const x = cell.X - center.X;
		int const y = cell.Y - center.Y;
		if (x * x + y * y <= radius * radius) {
			found.push_back(object->Fetch_ID());
		}
	}
}


std::vector<int> GameHostClass::Objects_Near(Script::CellType cell, int radius) const
{
	std::vector<int> found;
	if (Is_On_Map(cell)) {
		Add_Near(found, Infantry, cell, radius);
		Add_Near(found, ::Units, cell, radius);
		Add_Near(found, Aircraft, cell, radius);
		Add_Near(found, Buildings, cell, radius);
	}
	return(found);
}


template<class T>
void Add_Units(std::vector<Script::HostClass::UnitType> & found, DynamicVectorClass<T *> const & objects)
{
	for (int index = 0; index < objects.Count(); index++) {
		T const * const object = objects[index];
		if (object != nullptr && object->IsActive && !object->IsInLimbo && object->Strength > 0
				&& (object->RTTI != RTTI_AIRCRAFT || object->In_Which_Layer() == LAYER_GROUND)) {
			found.push_back({object->Fetch_ID(), object->House->HeapID, To_Cell(object->Get_Coord().As_Cell())});
		}
	}
}


std::vector<Script::HostClass::UnitType> GameHostClass::Units(void) const
{
	std::vector<UnitType> found;
	Add_Units(found, Infantry);
	Add_Units(found, ::Units);
	Add_Units(found, Aircraft);
	return(found);
}


std::vector<int> GameHostClass::Houses(void) const
{
	std::vector<int> found;
	for (int index = 0; index < ::Houses.Count(); index++) {
		HouseClass const * const house = ::Houses[index];
		if (house != nullptr && !house->IsObserver && !house->Class->IsMultiplayPassive) {
			found.push_back(index);
		}
	}
	return(found);
}


int GameHostClass::House_Credits(int id) const
{
	HouseClass * const house = Find_House(id);
	return(house != nullptr ? house->Available_Money() : 0);
}


void GameHostClass::Add_House_Credits(int id, int amount)
{
	HouseClass * const house = Find_House(id);
	if (house == nullptr) {
		return;
	}
	if (amount >= 0) {
		house->Refund_Money(std::min(amount, INT_MAX - std::max<int>(house->Credits, 0)), INCOME_TRIGGER);
	} else {
		// Negating the lowest int would overflow.
		house->Spend_Money(std::min(-std::max(amount, -INT_MAX), house->Available_Money()));
	}
}


bool GameHostClass::Is_House_Human(int id) const
{
	HouseClass const * const house = Find_House(id);
	return(house != nullptr && house->Is_Human_Player());
}


bool GameHostClass::Is_House_Defeated(int id) const
{
	HouseClass const * const house = Find_House(id);
	return(house == nullptr || house->IsDefeated);
}


bool GameHostClass::Is_House_Low_Power(int id) const
{
	HouseClass const * const house = Find_House(id);
	return(house != nullptr && house->Power_Fraction() < 1);
}


void Show_Message(std::string const & text)
{
	if (PlayerPtr != nullptr) {
		Session.Messages.Add_Message(nullptr, 0, text.c_str(), PlayerPtr->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}


void GameHostClass::Message_House(int id, std::string const & text)
{
	if (PlayerPtr != nullptr && PlayerPtr->HeapID == id) {
		Show_Message(text);
	}
}


void GameHostClass::Add_Types(lua_State * lua)
{
	LuaApi::Add_Building_Types(lua);
	LuaApi::Add_Cell_Types(lua);
	LuaApi::Add_Effect_Types(lua);
	LuaApi::Add_House_Types(lua);
	LuaApi::Add_Rules_Types(lua);
	LuaApi::Add_Super_Types(lua);
	LuaApi::Add_Team_Types(lua);
	LuaApi::Add_Trigger_Types(lua);
	LuaApi::Add_Unit_Types(lua);
	LuaApi::Add_World_Types(lua);
}


void GameHostClass::Add_Functions(lua_State * lua)
{
	LuaApi::Add_Cell_Functions(lua);
	LuaApi::Add_Effect_Functions(lua);
	LuaApi::Add_House_Functions(lua);
	LuaApi::Add_Rules_Functions(lua);
	LuaApi::Add_Super_Functions(lua);
	LuaApi::Add_Team_Functions(lua);
	LuaApi::Add_Trigger_Functions(lua);
	LuaApi::Add_World_Functions(lua);
}


GameHostClass Host;
std::unique_ptr<Script::RuntimeClass> Runtime;

// The scripts the map asks for, and then the files that run, in order.
std::vector<std::string> MapRequests;
std::vector<std::string> FileNames;

// The scripts that the map file itself holds, by name, and why the first bad one cannot run.
std::map<std::string, std::string> MapTexts;
std::string MapError;
bool IsStopShown = false;

// The rules keys that only scripts read, by lower-case section and key.
using RulesKeyType = std::pair<std::string, std::string>;
std::map<RulesKeyType, std::string> RulesKeys;
constexpr char const * RULES_PREFIX = "lua.";


std::string Lower(std::string text)
{
	for (char & letter : text) {
		if (letter >= 'A' && letter <= 'Z') {
			letter = char(letter ^ 0x20);
		}
	}
	return(text);
}


// A script name is a bare file name, so that a map cannot point outside the game's files.
bool Is_File_Name(std::string const & name)
{
	return(name.size() > 4 && name.size() <= 64 && name.ends_with(".lua")
		&& std::all_of(name.begin(), name.end(), [](char letter) {
			return((letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '_' || letter == '-' || letter == '.');
		}));
}


std::vector<std::string> Read_List(CCINIClass const & ini, char const * section)
{
	std::vector<std::string> names;
	for (int index = 0; index < ini.Entry_Count(section); index++) {
		names.push_back(Lower(ini.Get_String(section, ini.Get_Entry(section, index))));
	}
	return(names);
}


bool Read_Source(std::string const & name, Script::SourceType & source, std::string & error)
{
	if (!Is_File_Name(name)) {
		error = "\"" + name + "\" is not a script file name";
		return(false);
	}
	auto const held = MapTexts.find(name);
	if (held != MapTexts.end()) {
		source.Name = name;
		source.Text = held->second;
		return(true);
	}
	CCFileClass file(name.c_str());
	if (!file.Is_Available()) {
		error = name + " is missing";
		return(false);
	}
	int const size = file.Size();
	if (size < 0 || size > Script::MAX_SCRIPT_SIZE) {
		error = name + " is larger than 1 MB";
		return(false);
	}
	source.Name = name;
	source.Text.resize(std::size_t(size));
	if (size != 0 && file.Read(source.Text.data(), size) != size) {
		error = name + " could not be read";
		return(false);
	}
	return(true);
}


template<class T>
void Add_Rules_Keys(CCINIClass const & ini, DynamicVectorClass<T *> const & types)
{
	for (int index = 0; index < types.Count(); index++) {
		char const * const section = types[index]->Name();
		int const count = ini.Entry_Count(section);
		for (int entry = 0; entry < count; entry++) {
			std::string const key = Lower(ini.Get_Entry(section, entry));
			if (key.starts_with(RULES_PREFIX)) {
				RulesKeys[RulesKeyType(Lower(section), key.substr(std::strlen(RULES_PREFIX)))] = ini.Get_String(section, ini.Get_Entry(section, entry));
			}
		}
	}
}


bool Serialize_Rules_Keys(SaveStreamClass & stream)
{
	std::vector<std::string> texts;
	if (stream.Is_Saving()) {
		for (auto const & [key, value] : RulesKeys) {
			texts.insert(texts.end(), {key.first, key.second, value});
		}
	}
	int count = int(texts.size());
	stream.Serialize(count);
	if (stream.Was_Error() || count < 0 || count > MAX_RULES_TEXTS || count % 3 != 0) {
		return(false);
	}
	texts.resize(std::size_t(count));
	for (std::string & text : texts) {
		stream.Serialize(text);
	}
	if (stream.Is_Loading()) {
		RulesKeys.clear();
		for (std::size_t index = 0; index < texts.size(); index += 3) {
			RulesKeys[RulesKeyType(texts[index], texts[index + 1])] = texts[index + 2];
		}
	}
	return(!stream.Was_Error());
}


bool Load_Files(std::string & error)
{
	Runtime.reset();
	IsStopShown = false;
	if (FileNames.empty()) {
		return(true);
	}

	std::vector<Script::SourceType> sources;
	for (std::string const & name : FileNames) {
		Script::SourceType source;
		if (!Read_Source(name, source, error)) {
			return(false);
		}
		sources.push_back(std::move(source));
	}

	std::unique_ptr<Script::RuntimeClass> runtime = std::make_unique<Script::RuntimeClass>(Host);
	if (!runtime->Load(sources, error)) {
		return(false);
	}
	Runtime = std::move(runtime);
	return(true);
}


bool Is_Wanted(Script::EventKind kind)
{
	return(Runtime != nullptr && Runtime->Has_Handlers(kind));
}


Script::EventType Make_Event(Script::EventKind kind)
{
	Script::EventType event;
	event.Kind = kind;
	return(event);
}

}


void Read_Map(CCINIClass const & ini)
{
	MapRequests = Read_List(ini, MAP_SECTION);
	MapTexts.clear();
	MapError.clear();
	for (int index = 0; index < ini.Entry_Count(MAP_SECTION); index++) {
		// Section names are case-sensitive, so the map's own spelling finds the section.
		std::string const section = ini.Get_String(MAP_SECTION, ini.Get_Entry(MAP_SECTION, index));
		int const count = ini.Entry_Count(section.c_str());
		if (count == 0) {
			continue;
		}
		std::vector<std::pair<std::string, std::string>> entries;
		for (int line = 0; line < count; line++) {
			char const * const entry = ini.Get_Entry(section.c_str(), line);
			entries.emplace_back(entry, ini.Get_String(section.c_str(), entry));
		}
		std::string text;
		std::string error;
		if (!Script::Join_Map_Lines(entries, text, error)) {
			MapError = "the map's script " + section + " can't be read: " + error;
			return;
		}
		DebugString("Lua: the map holds the script %s (%d bytes)\n", section.c_str(), int(text.size()));
		MapTexts[Lower(section)] = std::move(text);
	}
}


void Read_Rules(CCINIClass const & ini)
{
	Add_Rules_Keys(ini, TechnoTypes);
	Add_Rules_Keys(ini, Weapons);
	Add_Rules_Keys(ini, Warheads);
}


std::string const * Find_Rules_Key(char const * section, char const * key)
{
	auto const entry = RulesKeys.find(RulesKeyType(Lower(section), Lower(key)));
	return(entry != RulesKeys.end() ? &entry->second : nullptr);
}


/// <summary>
/// Loads the scripts of the mod and the map for a new game and queues match_start. Every machine
/// must load the same scripts; the start state checksum covers them.
/// </summary>
/// <param name="error">Receives the reason when a script is missing or does not load.</param>
/// <returns>bool; Can the game start? This is true when there are no scripts.</returns>
bool Start(std::string & error)
{
	FileNames.clear();
	if (!MapError.empty()) {
		error = MapError;
		return(false);
	}

	std::vector<std::string> optional;
	CCFileClass file(LIST_FILE);
	if (file.Is_Available()) {
		CCINIClass ini;
		ini.Load(file, false);
		FileNames = Read_List(ini, ALWAYS_SECTION);
		optional = Read_List(ini, MAP_SECTION);
	}
	for (std::string const & name : MapRequests) {
		if (MapTexts.contains(name)) {
			if (std::find(FileNames.begin(), FileNames.end(), name) != FileNames.end()) {
				error = "the map and the mod both have a script named " + name;
				return(false);
			}
		} else if (std::find(optional.begin(), optional.end(), name) == optional.end()) {
			error = "the map needs the script " + name + ", which is neither in the map nor in [MapScripts] of SCRIPTS.INI";
			return(false);
		}
	}

	// The mod's order decides for its own scripts; the scripts that the map holds follow them.
	for (std::string const & name : optional) {
		if (!MapTexts.contains(name) && std::find(MapRequests.begin(), MapRequests.end(), name) != MapRequests.end()) {
			FileNames.push_back(name);
		}
	}
	for (std::string const & name : MapRequests) {
		if (MapTexts.contains(name)) {
			FileNames.push_back(name);
		}
	}

	if (!Load_Files(error)) {
		return(false);
	}
	if (Runtime != nullptr) {
		Runtime->Queue(Make_Event(Script::EventKind::MATCH_START));
	}
	return(true);
}


void Clear(void)
{
	Runtime.reset();
	MapRequests.clear();
	MapTexts.clear();
	MapError.clear();
	FileNames.clear();
	RulesKeys.clear();
	IsStopShown = false;
}


/// <summary>
/// Saves the scripts' data and the map's own scripts, or loads the save's scripts and puts their
/// data back. A load fails when a script file is missing or has changed since the save.
/// </summary>
bool Serialize(SaveStreamClass & stream)
{
	std::vector<unsigned char> bytes;
	if (stream.Is_Saving() && Runtime != nullptr) {
		Runtime->Save(bytes);
	}

	int count = int(FileNames.size());
	stream.Serialize(count);
	if (stream.Was_Error() || count < 0 || count > 4096) {
		return(false);
	}
	FileNames.resize(std::size_t(count));
	std::map<std::string, std::string> held;
	for (std::string & name : FileNames) {
		stream.Serialize(name);
		bool isheld = stream.Is_Saving() && MapTexts.contains(name);
		stream.Serialize(isheld);
		if (isheld) {
			std::string text = stream.Is_Saving() ? MapTexts[name] : std::string();
			stream.Serialize(text);
			held[name] = std::move(text);
		}
	}
	MapTexts = std::move(held);
	stream.Serialize(bytes);
	if (!Serialize_Rules_Keys(stream) || stream.Was_Error()) {
		return(false);
	}

	if (stream.Is_Loading()) {
		std::string error;
		if (!Load_Files(error) || (Runtime != nullptr && !Runtime->Restore(bytes, error))) {
			DebugString("Lua: the save can't be loaded: %s\n", error.c_str());
			Runtime.reset();
			return(false);
		}
	}
	return(true);
}


void Run_Frame(void)
{
	if (Runtime == nullptr) {
		return;
	}
	Runtime->Run_Frame();
	if (!Runtime->Stop_Reason().empty() && !IsStopShown) {
		IsStopShown = true;
		Show_Message("The scripts stopped: " + Runtime->Stop_Reason());
	}
}


/// <summary>
/// Lets the scripts change damage before it is applied.
/// </summary>
/// <returns>int; the damage to apply, which is zero when a script cancels it</returns>
int Before_Damage(TechnoClass const & target, TechnoClass const * source, int damage, WarheadTypeClass const * warhead)
{
	if (!Is_Wanted(Script::EventKind::BEFORE_DAMAGE)) {
		return(damage);
	}
	return(Runtime->Before_Damage(target.Fetch_ID(), source != nullptr ? source->Fetch_ID() : 0, damage,
		warhead != nullptr ? warhead->Name() : ""));
}


// Shows the reason for a refusal to the house's own player.
static bool Is_Allowed(Script::DecisionType const & decision, HouseClass const & house)
{
	if (decision.IsCanceled && !decision.Reason.empty() && &house == PlayerPtr) {
		Show_Message(decision.Reason);
	}
	return(!decision.IsCanceled);
}


// The target is not on the map for a weapon without one.
static Script::EventType Superweapon_Event(Script::EventKind kind, SuperClass const & super, Cell const & cell)
{
	Script::EventType event = Make_Event(kind);
	event.Fields.emplace_back("house", Script::HouseType{super.House->HeapID});
	event.Fields.emplace_back("name", std::string(super.Class->Name()));
	if (Is_On_Map(To_Cell(cell))) {
		event.Fields.emplace_back("cell", To_Cell(cell));
	}
	return(event);
}


bool Before_Build(HouseClass const & house, TechnoTypeClass const & type, int & price)
{
	if (!Is_Wanted(Script::EventKind::BEFORE_BUILD)) {
		return(true);
	}
	Script::DecisionType const decision = Runtime->Before_Build(house.HeapID, type.Name(), price);
	price = decision.Amount;
	return(Is_Allowed(decision, house));
}


bool Before_Capture(TechnoClass const & target, FootClass const & source)
{
	if (!Is_Wanted(Script::EventKind::BEFORE_CAPTURE)) {
		return(true);
	}
	Script::EventType event = Make_Event(Script::EventKind::BEFORE_CAPTURE);
	event.Fields.emplace_back("object", Script::ObjectType{target.Fetch_ID()});
	event.Fields.emplace_back("house", Script::HouseType{source.House->HeapID});
	event.Fields.emplace_back("by", Script::ObjectType{source.Fetch_ID()});
	return(Is_Allowed(Runtime->Decide(event), *source.House));
}


bool Before_Superweapon(SuperClass const & super, Cell const & cell)
{
	if (!Is_Wanted(Script::EventKind::BEFORE_SUPERWEAPON)) {
		return(true);
	}
	return(Is_Allowed(Runtime->Decide(Superweapon_Event(Script::EventKind::BEFORE_SUPERWEAPON, super, cell)), *super.House));
}


/// <summary>
/// Asks the scripts if the unit may pick up the crate, and what is in it.
/// </summary>
/// <param name="content">Receives the content that a script chose, and is unchanged otherwise.</param>
bool Before_Crate(FootClass const & object, Cell const & cell, CrateType & content)
{
	if (!Is_Wanted(Script::EventKind::BEFORE_CRATE)) {
		return(true);
	}
	Script::EventType event = Make_Event(Script::EventKind::BEFORE_CRATE);
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("cell", To_Cell(cell));
	Script::DecisionType const decision = Runtime->Decide(event);
	if (!decision.Choice.empty()) {
		for (int crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
			if (stricmp(CrateNames[crate], decision.Choice.c_str()) == 0) {
				content = CrateType(crate);
				return(Is_Allowed(decision, *object.House));
			}
		}
		DebugString("Lua: there is no crate content named '%s'\n", decision.Choice.c_str());
	}
	return(Is_Allowed(decision, *object.House));
}


void Damaged(TechnoClass const & target, TechnoClass const * source, int damage)
{
	if (!Is_Wanted(Script::EventKind::DAMAGED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::DAMAGED);
	event.Fields.emplace_back("target", Script::ObjectType{target.Fetch_ID()});
	if (source != nullptr) {
		event.Fields.emplace_back("source", Script::ObjectType{source->Fetch_ID()});
	}
	event.Fields.emplace_back("amount", std::int64_t(damage));
	Runtime->Queue(std::move(event));
}


void Destroyed(TechnoClass const & object, TechnoClass const * source)
{
	if (NotDestroyedCount > 0 || !Is_Wanted(Script::EventKind::DESTROYED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::DESTROYED);
	event.Fields.emplace_back("object_id", std::int64_t(object.Fetch_ID()));
	event.Fields.emplace_back("type", std::string(object.TClass->Name()));
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("cell", To_Cell(object.Get_Coord().As_Cell()));
	event.Fields.emplace_back("cost", std::int64_t(object.TClass->Cost_Of(object.House)));
	if (source != nullptr) {
		event.Fields.emplace_back("killer_house", Script::HouseType{source->House->HeapID});
	}
	Runtime->Queue(std::move(event));
}


void Created(TechnoClass const & object)
{
	if (!Is_Wanted(Script::EventKind::CREATED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::CREATED);
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	Runtime->Queue(std::move(event));
}


/// <summary>
/// Gives the script data of an object to the one that takes its place, as when a vehicle
/// deploys into a building.
/// </summary>
void Replaced(TechnoClass const & object, TechnoClass const & replacement)
{
	if (Runtime != nullptr) {
		Runtime->Move_Object_Data(object.Fetch_ID(), replacement.Fetch_ID());
	}
}


void Captured(BuildingClass const & building, HouseClass const & oldhouse)
{
	if (!Is_Wanted(Script::EventKind::CAPTURED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::CAPTURED);
	event.Fields.emplace_back("object", Script::ObjectType{building.Fetch_ID()});
	event.Fields.emplace_back("old_house", Script::HouseType{oldhouse.HeapID});
	event.Fields.emplace_back("new_house", Script::HouseType{building.House->HeapID});
	Runtime->Queue(std::move(event));
}


/// <summary>
/// Tells the scripts that a map trigger runs its actions.
/// </summary>
/// <param name="object">What set it off, or NULL.</param>
/// <param name="cell">Where it was set off, or CELL_NONE.</param>
void Triggered(TriggerClass const & trigger, ObjectClass const * object, Cell const & cell)
{
	if (!Is_Wanted(Script::EventKind::TRIGGER)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::TRIGGER);
	event.Fields.emplace_back("name", std::string(trigger.Class->Full_Name()));
	event.Fields.emplace_back("code", std::string(trigger.Class->Name()));
	event.Fields.emplace_back("house", Script::HouseType{trigger.Class->House->HeapID});
	if (object != nullptr && object->IsActive && object->Is_Techno()) {
		event.Fields.emplace_back("object", Script::ObjectType{object->Fetch_ID()});
	}
	if (cell != CELL_NONE && Is_On_Map(To_Cell(cell))) {
		event.Fields.emplace_back("cell", To_Cell(cell));
	}
	Runtime->Queue(std::move(event));
}


void House_Defeated(HouseClass const & house)
{
	if (!Is_Wanted(Script::EventKind::HOUSE_DEFEATED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::HOUSE_DEFEATED);
	event.Fields.emplace_back("house", Script::HouseType{house.HeapID});
	Runtime->Queue(std::move(event));
}


// Queues an event about an object that a factory makes.
static void Queue_Production(Script::EventKind kind, TechnoClass const & object, int price)
{
	if (!Is_Wanted(kind)) {
		return;
	}
	Script::EventType event = Make_Event(kind);
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("type", std::string(object.TClass->Name()));
	event.Fields.emplace_back("price", std::int64_t(price));
	Runtime->Queue(std::move(event));
}


void Production_Started(TechnoClass const & object, int price)
{
	Queue_Production(Script::EventKind::PRODUCTION_STARTED, object, price);
}


void Production_Finished(TechnoClass const & object)
{
	Queue_Production(Script::EventKind::PRODUCTION_FINISHED, object, object.PurchasePrice);
}


void Production_Cancelled(TechnoClass const & object)
{
	Queue_Production(Script::EventKind::PRODUCTION_CANCELLED, object, object.PurchasePrice);
}


/// <summary>
/// Tells the scripts that a house used a superweapon.
/// </summary>
/// <param name="cell">The target, which is not on the map for a weapon without one.</param>
void Superweapon_Fired(SuperClass const & super, Cell const & cell)
{
	if (!Is_Wanted(Script::EventKind::SUPERWEAPON_FIRED)) {
		return;
	}
	Runtime->Queue(Superweapon_Event(Script::EventKind::SUPERWEAPON_FIRED, super, cell));
}


void Crate_Taken(FootClass const & object, char const * content, Cell const & cell)
{
	if (!Is_Wanted(Script::EventKind::CRATE_TAKEN)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::CRATE_TAKEN);
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("cell", To_Cell(cell));
	event.Fields.emplace_back("content", std::string(content));
	Runtime->Queue(std::move(event));
}


void Promoted(TechnoClass const & object)
{
	if (!Is_Wanted(Script::EventKind::PROMOTED)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::PROMOTED);
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("rank", std::string(object.Veterancy.Is_Elite() ? "elite" : "veteran"));
	Runtime->Queue(std::move(event));
}


static void Queue_Transport(Script::EventKind kind, FootClass const & object, TechnoClass const & transport)
{
	if (!Is_Wanted(kind)) {
		return;
	}
	Script::EventType event = Make_Event(kind);
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("transport", Script::ObjectType{transport.Fetch_ID()});
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	Runtime->Queue(std::move(event));
}


void Entered_Transport(FootClass const & object, TechnoClass const & transport)
{
	Queue_Transport(Script::EventKind::ENTERED_TRANSPORT, object, transport);
}


void Left_Transport(FootClass const & object, TechnoClass const & transport)
{
	Queue_Transport(Script::EventKind::LEFT_TRANSPORT, object, transport);
}


/// <summary>
/// Tells the scripts that an object is sold. Call it before the object leaves the map.
/// </summary>
/// <param name="price">The money that its house got back.</param>
void Sold(TechnoClass const & object, int price)
{
	if (!Is_Wanted(Script::EventKind::SOLD)) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::SOLD);
	event.Fields.emplace_back("object_id", std::int64_t(object.Fetch_ID()));
	event.Fields.emplace_back("type", std::string(object.TClass->Name()));
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	event.Fields.emplace_back("cell", To_Cell(object.Get_Coord().As_Cell()));
	event.Fields.emplace_back("price", std::int64_t(price));
	Runtime->Queue(std::move(event));
}


void Repaired(TechnoClass const & object)
{
	if (!Is_Wanted(Script::EventKind::REPAIRED) || object.Strength < object.TClass->MaxStrength) {
		return;
	}
	Script::EventType event = Make_Event(Script::EventKind::REPAIRED);
	event.Fields.emplace_back("object", Script::ObjectType{object.Fetch_ID()});
	event.Fields.emplace_back("house", Script::HouseType{object.House->HeapID});
	Runtime->Queue(std::move(event));
}


void Alliance_Changed(HouseClass const & house, HouseClass const & other, bool isally)
{
	Script::EventKind const kind = isally ? Script::EventKind::ALLIANCE_MADE : Script::EventKind::ALLIANCE_BROKEN;
	if (!Is_Wanted(kind)) {
		return;
	}
	Script::EventType event = Make_Event(kind);
	event.Fields.emplace_back("house", Script::HouseType{house.HeapID});
	event.Fields.emplace_back("other", Script::HouseType{other.HeapID});
	Runtime->Queue(std::move(event));
}


/// <summary>
/// Answers a script's question or presses its button for the house.
/// </summary>
/// <returns>bool; Did the click still count?</returns>
bool Press(HouseClass const & house, int number, int answer)
{
	return(Runtime != nullptr && Runtime->Press(house.HeapID, number, answer));
}


Script::PanelType Panel(HouseClass const & house)
{
	return(Runtime != nullptr ? Runtime->Panel(house.HeapID) : Script::PanelType());
}


bool Is_Running(void)
{
	return(Runtime != nullptr);
}


unsigned int Checksum(void)
{
	return(Runtime != nullptr ? Runtime->Checksum(Frame) : 0);
}


/// <summary>
/// Adds one row per script file, one for the rules keys and one for the scripts' data, so that the start check stops
/// a game whose machines have different scripts and the log names the script. Adds nothing
/// when the mod has no scripts.
/// </summary>
void Add_Parts(std::vector<StateHash::Part> & parts)
{
	if (Runtime == nullptr) {
		return;
	}
	for (Script::RuntimeClass::FileType const & file : Runtime->Files()) {
		Script::HashClass hash;
		hash.Add(file.Name);
		hash.Add(file.Digest.data(), file.Digest.size());
		parts.push_back({file.Name, 1, hash.Folded()});
	}

	Script::HashClass keys;
	for (auto const & [key, value] : RulesKeys) {
		keys.Add(key.first);
		keys.Add(key.second);
		keys.Add(value);
	}
	parts.push_back({"ScriptRules", int(RulesKeys.size()), keys.Folded()});

	std::vector<std::uint8_t> bytes;
	Runtime->Save(bytes);
	Script::HashClass hash;
	hash.Add(bytes.data(), bytes.size());
	parts.push_back({"ScriptData", int(Runtime->Files().size()), hash.Folded()});
}


void Print_Report(FILE * fp)
{
	if (Runtime == nullptr) {
		return;
	}
	fprintf(fp, "\n----- Mod scripts -----\n");
	fprintf(fp, "Checksum: %08x\n", Checksum());
	if (!Runtime->Stop_Reason().empty()) {
		fprintf(fp, "Stopped: %s\n", Runtime->Stop_Reason().c_str());
	}

	fprintf(fp, "\nLatest calls that changed the game, oldest first:\n");
	for (std::string const & line : Runtime->Recent_Calls()) {
		fprintf(fp, "%s\n", line.c_str());
	}
	fprintf(fp, "\nSaved data:\n");
	for (std::string const & line : Runtime->Describe_State()) {
		fprintf(fp, "%s\n", line.c_str());
	}
}


NotDestroyedClass::NotDestroyedClass(void)
{
	NotDestroyedCount++;
}


NotDestroyedClass::~NotDestroyedClass(void)
{
	NotDestroyedCount--;
}

}
