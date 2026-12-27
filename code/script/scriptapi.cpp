/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The functions that scripts call to read and change the game.

#include "script/scriptbind.h"
#include "script/scriptimpl.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstring>
#include <new>
#include <system_error>
#include <type_traits>

namespace Script
{

namespace {

constexpr char const * STATE_TYPE = "saved table";
constexpr char const * SUBSCRIPTION_TYPE = "subscription";
constexpr char const * DECISION_TYPE = "OpenTS.Decision";

constexpr char const * STATE_LIMIT_TEXT = "the scripts keep more than %d values in state and data";

constexpr lua_Integer MODIFIER_LIMIT = 1000000000;
constexpr lua_Integer MAX_TIMER_FRAMES = 10000000;
constexpr std::size_t MAX_REASON = 200;


}


// ---- Reading arguments ----

int Check_Int(lua_State * lua, int index)
{
	lua_Integer const value = luaL_checkinteger(lua, index);
	luaL_argcheck(lua, value >= INT_MIN && value <= INT_MAX, index, "number out of range");
	return(int(value));
}


void Push_Handle(lua_State * lua, char const * type, int id)
{
	int * const handle = static_cast<int *>(lua_newuserdatauv(lua, sizeof(int), 0));
	*handle = id;
	luaL_setmetatable(lua, type);
}


int Handle_ID(lua_State * lua, int index, char const * type)
{
	return(*static_cast<int *>(luaL_checkudata(lua, index, type)));
}


void Push_Cell(lua_State * lua, CellType cell)
{
	lua_createtable(lua, 0, 2);
	lua_pushinteger(lua, cell.X);
	lua_setfield(lua, -2, "x");
	lua_pushinteger(lua, cell.Y);
	lua_setfield(lua, -2, "y");
	luaL_setmetatable(lua, CELL_TYPE);
}


CellType Check_Cell(lua_State * lua, int index)
{
	index = lua_absindex(lua, index);
	if (!lua_istable(lua, index) && Test_State(lua, index) == nullptr) {
		luaL_error(lua, "a cell must be a table such as { x = 10, y = 20 }");
	}
	int values[2] = {};
	char const * const names[2] = {"x", "y"};
	for (int part = 0; part < 2; part++) {
		lua_getfield(lua, index, names[part]);
		int isnumber = 0;
		lua_Integer const value = lua_tointegerx(lua, -1, &isnumber);
		if (isnumber == 0 || value < INT_MIN || value > INT_MAX) {
			luaL_error(lua, "a cell needs whole numbers for x and y");
		}
		values[part] = int(value);
		lua_pop(lua, 1);
	}
	return(CellType{values[0], values[1]});
}


std::string Cell_Text(CellType cell)
{
	return(std::to_string(cell.X) + "," + std::to_string(cell.Y));
}


int Push_Handles(lua_State * lua, char const * type, std::vector<int> ids)
{
	std::sort(ids.begin(), ids.end());
	ImplType::From(lua).Charge(lua, std::int64_t(ids.size()) * 4);
	lua_createtable(lua, int(ids.size()), 0);
	for (std::size_t index = 0; index < ids.size(); index++) {
		Push_Handle(lua, type, ids[index]);
		lua_rawseti(lua, -2, lua_Integer(index) + 1);
	}
	return(1);
}


void Push_Ini_Value(lua_State * lua, std::string const & value)
{
	std::int64_t number = 0;
	char const * const end = value.data() + value.size();
	std::from_chars_result const result = std::from_chars(value.data(), end, number);
	std::string lower = value;
	for (char & letter : lower) {
		letter = letter >= 'A' && letter <= 'Z' ? char(letter + ('a' - 'A')) : letter;
	}
	if (result.ec == std::errc() && result.ptr == end) {
		lua_pushinteger(lua, number);
	} else if (lower == "yes" || lower == "true") {
		lua_pushboolean(lua, true);
	} else if (lower == "no" || lower == "false") {
		lua_pushboolean(lua, false);
	} else {
		lua_pushlstring(lua, value.data(), value.size());
	}
}


void Charge(lua_State * lua, std::int64_t instructions)
{
	ImplType::From(lua).Charge(lua, instructions);
}


void Check_Running(lua_State * lua)
{
	if (ImplType::From(lua).IsLoading) {
		luaL_error(lua, "the match can't be read while scripts load; use on(\"match_start\", ...)");
	}
}


void Begin_Change(lua_State * lua, std::string const & text)
{
	ImplType::From(lua).Begin_Change(lua, text);
}


namespace {

// The ID of an object that is still in the game.
int Check_Object(lua_State * lua, int index)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Handle_ID(lua, index, OBJECT_TYPE);
	impl.Charge(lua, 5);
	if (!impl.Host.Is_Object(id)) {
		luaL_error(lua, "object %d no longer exists; check :is_valid() first", id);
	}
	return(id);
}


int Check_House(lua_State * lua, int index)
{
	ImplType::From(lua).Charge(lua, 5);
	return(Handle_ID(lua, index, HOUSE_TYPE));
}


// ---- Saved tables ----

struct StateType
{
	TablePtr Table;
};


TablePtr & Check_State(lua_State * lua, int index)
{
	return(static_cast<StateType *>(luaL_checkudata(lua, index, STATE_TYPE))->Table);
}


void Push_Value(lua_State * lua, ValueType const & value)
{
	if (TablePtr const * const table = std::get_if<TablePtr>(&value)) {
		Push_State(lua, *table);
	} else {
		Push_Copy(lua, value);
	}
}


int State_Index(lua_State * lua)
{
	TablePtr const & table = Check_State(lua, 1);
	int const type = lua_type(lua, 2);
	if (type != LUA_TSTRING && type != LUA_TBOOLEAN && lua_isinteger(lua, 2) == 0) {
		lua_pushnil(lua);
		return(1);
	}
	ValueType const * const value = table->Find(To_Key(lua, 2));
	Push_Value(lua, value != nullptr ? *value : ValueType());
	return(1);
}


int State_Newindex(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	TablePtr const & table = Check_State(lua, 1);
	if (table->Is_Removed()) {
		return(luaL_error(lua, "this table was removed from state or data, so it can't be changed"));
	}
	KeyType const key = To_Key(lua, 2);
	ValueType const * const old = table->Find(key);

	// Storing a table copies it. Storing a table where it already is keeps it, so that the
	// script's own reference stays usable.
	if (TablePtr const * const same = Test_State(lua, 3)) {
		if (old != nullptr && *old == ValueType(*same)) {
			return(0);
		}
	}
	ValueType value = To_Value(lua, 3);
	int const change = Count_Entries(value) - (old != nullptr ? Count_Entries(*old) : 0);
	impl.Charge(lua, 5 + (old != nullptr ? Count_Entries(*old) : 0));
	if (change > 0 && impl.StateCount + change > impl.Limits.StateEntries) {
		return(luaL_error(lua, STATE_LIMIT_TEXT, impl.Limits.StateEntries));
	}
	impl.StateCount += change;
	table->Set(key, std::move(value));
	return(0);
}


int State_Len(lua_State * lua)
{
	lua_pushinteger(lua, Check_State(lua, 1)->Length());
	return(1);
}


int State_Equal(lua_State * lua)
{
	TablePtr const * const left = Test_State(lua, 1);
	TablePtr const * const right = Test_State(lua, 2);
	lua_pushboolean(lua, left != nullptr && right != nullptr && *left == *right);
	return(1);
}


int State_Collect(lua_State * lua)
{
	static_cast<StateType *>(luaL_checkudata(lua, 1, STATE_TYPE))->~StateType();
	return(0);
}


// ---- Handles ----

// The metamethods of every kind of handle. Upvalue 1 is the name of the kind.
char const * Upvalue_Type(lua_State * lua)
{
	return(lua_tostring(lua, lua_upvalueindex(1)));
}


// Upvalue 2 is the table of methods, and upvalue 3 is the table of functions that read a field.
int Handle_Index(lua_State * lua)
{
	int const id = Handle_ID(lua, 1, Upvalue_Type(lua));
	if (lua_type(lua, 2) == LUA_TSTRING && std::strcmp(lua_tostring(lua, 2), "id") == 0) {
		lua_pushinteger(lua, id);
		return(1);
	}
	lua_pushvalue(lua, 2);
	if (lua_rawget(lua, lua_upvalueindex(2)) != LUA_TNIL) {
		return(1);
	}
	lua_pushvalue(lua, 2);
	if (lua_rawget(lua, lua_upvalueindex(3)) != LUA_TNIL) {
		lua_pushvalue(lua, 1);
		lua_call(lua, 1, 1);
	}
	return(1);
}


int Handle_Equal(lua_State * lua)
{
	char const * const type = Upvalue_Type(lua);
	int const * const left = static_cast<int const *>(luaL_testudata(lua, 1, type));
	int const * const right = static_cast<int const *>(luaL_testudata(lua, 2, type));
	lua_pushboolean(lua, left != nullptr && right != nullptr && *left == *right);
	return(1);
}


int Handle_Text(lua_State * lua)
{
	char const * const type = Upvalue_Type(lua);
	lua_pushfstring(lua, "%s %d", type, Handle_ID(lua, 1, type));
	return(1);
}


// The current script's data for the ID, as a saved table.
int Push_Data(lua_State * lua, ImplType::DataType & data, int id)
{
	TablePtr & table = data[id];
	if (table == nullptr) {
		table = std::make_shared<TableClass>();
	}
	Push_State(lua, table);
	return(1);
}


ImplType::ScriptType & Current_Script(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	return(impl.Scripts[std::size_t(impl.CurrentScript)]);
}


int Object_Data(lua_State * lua)
{
	Check_Running(lua);
	int const id = Check_Object(lua, 1);
	return(Push_Data(lua, Current_Script(lua).ObjectData, id));
}


int House_Data(lua_State * lua)
{
	Check_Running(lua);
	int const id = Check_House(lua, 1);
	return(Push_Data(lua, Current_Script(lua).HouseData, id));
}


// Replaces all of the data. Setting it to nil clears it.
int Set_Data(lua_State * lua, ImplType::DataType & data, int id)
{
	ImplType & impl = ImplType::From(lua);
	TablePtr table = std::make_shared<TableClass>();
	if (!lua_isnil(lua, 3)) {
		ValueType const value = To_Value(lua, 3);
		TablePtr const * const copy = std::get_if<TablePtr>(&value);
		if (copy == nullptr) {
			return(luaL_error(lua, "data must be a table, such as { shield = 100 }"));
		}
		table = *copy;
	}

	TablePtr & place = data[id];
	int const change = table->Count() - (place != nullptr ? place->Count() : 0);
	if (change > 0 && impl.StateCount + change > impl.Limits.StateEntries) {
		return(luaL_error(lua, STATE_LIMIT_TEXT, impl.Limits.StateEntries));
	}
	impl.StateCount += change;
	if (place != nullptr) {
		place->Mark_Removed();
	}
	place = table;
	return(0);
}


void Check_Data_Field(lua_State * lua, char const * type)
{
	if (lua_type(lua, 2) != LUA_TSTRING || std::strcmp(lua_tostring(lua, 2), "data") != 0) {
		luaL_error(lua, "only .data can be set on this %s; keep your own values in it", type);
	}
	Check_Running(lua);
}


int Object_Newindex(lua_State * lua)
{
	Check_Data_Field(lua, OBJECT_TYPE);
	int const id = Check_Object(lua, 1);
	return(Set_Data(lua, Current_Script(lua).ObjectData, id));
}


int House_Newindex(lua_State * lua)
{
	Check_Data_Field(lua, HOUSE_TYPE);
	int const id = Check_House(lua, 1);
	return(Set_Data(lua, Current_Script(lua).HouseData, id));
}


int Object_Is_Valid(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, 5);
	lua_pushboolean(lua, impl.Host.Is_Object(Handle_ID(lua, 1, OBJECT_TYPE)));
	return(1);
}


int Object_Type(lua_State * lua)
{
	int const id = Check_Object(lua, 1);
	std::string const type = ImplType::From(lua).Host.Object_Type(id);
	lua_pushlstring(lua, type.data(), type.size());
	return(1);
}


int Object_House(lua_State * lua)
{
	int const id = Check_Object(lua, 1);
	Push_Handle(lua, HOUSE_TYPE, ImplType::From(lua).Host.Object_House(id));
	return(1);
}


int Object_Cell(lua_State * lua)
{
	int const id = Check_Object(lua, 1);
	Push_Cell(lua, ImplType::From(lua).Host.Object_Cell(id));
	return(1);
}


int Object_Health(lua_State * lua)
{
	int const id = Check_Object(lua, 1);
	lua_pushinteger(lua, ImplType::From(lua).Host.Object_Health(id));
	return(1);
}


int Object_Set_Health(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_Object(lua, 1);
	int const health = Check_Int(lua, 2);
	luaL_argcheck(lua, health >= 1, 2, "health must be at least 1; use :destroy() to destroy an object");
	impl.Begin_Change(lua, "set_health " + std::to_string(id) + " " + std::to_string(health));
	impl.Host.Set_Object_Health(id, health);
	return(0);
}


int Object_Destroy(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_Object(lua, 1);
	impl.Begin_Change(lua, "destroy " + std::to_string(id));
	impl.Host.Destroy_Object(id);
	return(0);
}


int Object_Order(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_Object(lua, 1);
	std::string const mission = luaL_checkstring(lua, 2);
	TargetType target;
	std::string text = "order " + std::to_string(id) + " " + mission;
	if (luaL_testudata(lua, 3, OBJECT_TYPE) != nullptr) {
		target = ObjectType{Check_Object(lua, 3)};
		text += " object " + std::to_string(std::get<ObjectType>(target).ID);
	} else if (!lua_isnoneornil(lua, 3)) {
		target = Check_Cell(lua, 3);
		text += " cell " + Cell_Text(std::get<CellType>(target));
	}
	impl.Begin_Change(lua, text);
	lua_pushboolean(lua, impl.Host.Order_Object(id, mission, target));
	return(1);
}


int House_Credits(lua_State * lua)
{
	int const id = Check_House(lua, 1);
	lua_pushinteger(lua, ImplType::From(lua).Host.House_Credits(id));
	return(1);
}


int House_Add_Credits(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_House(lua, 1);
	int const amount = Check_Int(lua, 2);
	impl.Begin_Change(lua, "add_credits " + std::to_string(id) + " " + std::to_string(amount));
	impl.Host.Add_House_Credits(id, amount);
	return(0);
}


int House_Is_Human(lua_State * lua)
{
	int const id = Check_House(lua, 1);
	lua_pushboolean(lua, ImplType::From(lua).Host.Is_House_Human(id));
	return(1);
}


int House_Is_Defeated(lua_State * lua)
{
	int const id = Check_House(lua, 1);
	lua_pushboolean(lua, ImplType::From(lua).Host.Is_House_Defeated(id));
	return(1);
}


int House_Message(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_House(lua, 1);
	std::string const text = luaL_checkstring(lua, 2);
	impl.Begin_Change(lua, "message " + std::to_string(id) + " " + text);
	impl.Host.Message_House(id, text);
	return(0);
}


constexpr luaL_Reg OBJECT_METHODS[] = {
	{"cell", Object_Cell},
	{"destroy", Object_Destroy},
	{"health", Object_Health},
	{"house", Object_House},
	{"is_valid", Object_Is_Valid},
	{"order", Object_Order},
	{"set_health", Object_Set_Health},
	{"type", Object_Type},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_METHODS[] = {
	{"add_credits", House_Add_Credits},
	{"credits", House_Credits},
	{"is_defeated", House_Is_Defeated},
	{"is_human", House_Is_Human},
	{"message", House_Message},
	{nullptr, nullptr},
};

constexpr luaL_Reg OBJECT_FIELDS[] = {
	{"data", Object_Data},
	{nullptr, nullptr},
};

constexpr luaL_Reg HOUSE_FIELDS[] = {
	{"data", House_Data},
	{nullptr, nullptr},
};


// ---- before_ events ----

ImplType::ModifiersType & Check_Modifiers(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, 5);
	if (impl.Modifiers == nullptr) {
		luaL_error(lua, "a before_ event can only be changed while its handler runs");
	}
	return(*impl.Modifiers);
}


ImplType::ModifiersType & Check_Amount(lua_State * lua)
{
	ImplType::ModifiersType & changes = Check_Modifiers(lua);
	if (!changes.HasAmount) {
		luaL_error(lua, "this event has no number to change; use e:cancel");
	}
	return(changes);
}


int Decision_Add(lua_State * lua)
{
	ImplType::ModifiersType & changes = Check_Amount(lua);
	lua_Integer const amount = std::clamp(luaL_checkinteger(lua, 2), -MODIFIER_LIMIT, MODIFIER_LIMIT);
	changes.Add = std::clamp<std::int64_t>(changes.Add + amount, -MODIFIER_LIMIT, MODIFIER_LIMIT);
	return(0);
}


int Decision_Percent(lua_State * lua)
{
	ImplType::ModifiersType & changes = Check_Amount(lua);
	lua_Integer const amount = std::clamp(luaL_checkinteger(lua, 2), -MODIFIER_LIMIT, MODIFIER_LIMIT);
	changes.Percent = std::clamp<std::int64_t>(changes.Percent + amount, -MODIFIER_LIMIT, MODIFIER_LIMIT);
	return(0);
}


int Decision_Cancel(lua_State * lua)
{
	ImplType::ModifiersType & changes = Check_Modifiers(lua);
	std::string const reason = luaL_optstring(lua, 2, "");
	luaL_argcheck(lua, reason.size() <= MAX_REASON, 2, "the reason must be at most 200 bytes long");
	changes.IsCanceled = true;
	if (changes.Reason.empty()) {
		changes.Reason = reason;
	}
	return(0);
}


int Decision_Choose(lua_State * lua)
{
	ImplType::ModifiersType & changes = Check_Modifiers(lua);
	std::string const choice = luaL_checkstring(lua, 2);
	if (!changes.HasChoice) {
		return(luaL_error(lua, "this event has nothing to choose"));
	}
	luaL_argcheck(lua, !choice.empty() && choice.size() <= MAX_REASON, 2, "the choice must be 1 to 200 bytes long");
	if (changes.Choice.empty()) {
		changes.Choice = choice;
	}
	return(0);
}


constexpr luaL_Reg DECISION_METHODS[] = {
	{"add", Decision_Add},
	{"cancel", Decision_Cancel},
	{"choose", Decision_Choose},
	{"percent", Decision_Percent},
	{nullptr, nullptr},
};


// ---- Registering handlers ----

ImplType & Check_Loading(lua_State * lua, char const * name)
{
	ImplType & impl = ImplType::From(lua);
	if (!impl.IsLoading) {
		luaL_error(lua, "%s() works only while the script loads, not inside a handler", name);
	}
	return(impl);
}


int Subscription_Switch(lua_State * lua, bool isoff)
{
	int const index = Handle_ID(lua, 1, SUBSCRIPTION_TYPE);
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, 5);
	impl.Handlers[std::size_t(index)].IsOff = isoff;
	return(0);
}


int Subscription_Off(lua_State * lua)
{
	return(Subscription_Switch(lua, true));
}


int Subscription_Resume(lua_State * lua)
{
	return(Subscription_Switch(lua, false));
}


constexpr luaL_Reg SUBSCRIPTION_METHODS[] = {
	{"off", Subscription_Off},
	{"resume", Subscription_Resume},
	{nullptr, nullptr},
};


int Upvalue_Script(lua_State * lua)
{
	return(int(lua_tointeger(lua, lua_upvalueindex(1))));
}


int Api_On(lua_State * lua)
{
	ImplType & impl = Check_Loading(lua, "on");
	std::string const name = luaL_checkstring(lua, 1);
	luaL_checktype(lua, 2, LUA_TFUNCTION);

	ImplType::HandlerType handler;
	handler.Script = Upvalue_Script(lua);
	handler.Name = impl.Scripts[handler.Script].Name + " " + name;
	for (int kind = 0; kind < int(EventKind::COUNT); kind++) {
		if (name == Event_Name(EventKind(kind))) {
			handler.Kind = EventKind(kind);
		}
	}
	if (handler.Kind == EventKind::COUNT) {
		return(luaL_error(lua, "there is no event named '%s'", name.c_str()));
	}
	if (!lua_isnoneornil(lua, 3)) {
		luaL_checktype(lua, 3, LUA_TTABLE);
		if (lua_getfield(lua, 3, "priority") != LUA_TNIL) {
			int isnumber = 0;
			handler.Priority = lua_tointegerx(lua, -1, &isnumber);
			if (isnumber == 0) {
				return(luaL_error(lua, "priority must be a whole number"));
			}
		}
		lua_pop(lua, 1);
	}

	lua_pushvalue(lua, 2);
	handler.Function = luaL_ref(lua, LUA_REGISTRYINDEX);
	impl.Handlers.push_back(std::move(handler));
	Push_Handle(lua, SUBSCRIPTION_TYPE, int(impl.Handlers.size()) - 1);
	return(1);
}


int Find_Timer(ImplType const & impl, int script, std::string const & name)
{
	for (std::size_t index = 0; index < impl.Handlers.size(); index++) {
		ImplType::HandlerType const & handler = impl.Handlers[index];
		if (handler.IsTimer && handler.Script == script && handler.Name == name) {
			return(int(index));
		}
	}
	return(-1);
}


std::string Timer_Name(ImplType const & impl, int script, std::string const & name)
{
	return(impl.Scripts[script].Name + " timer " + name);
}


int Api_Timer(lua_State * lua)
{
	ImplType & impl = Check_Loading(lua, "timer");
	ImplType::HandlerType handler;
	handler.Script = Upvalue_Script(lua);
	handler.IsTimer = true;
	std::string const name = luaL_checkstring(lua, 1);
	handler.Name = Timer_Name(impl, handler.Script, name);
	luaL_checktype(lua, 2, LUA_TFUNCTION);
	if (Find_Timer(impl, handler.Script, handler.Name) >= 0) {
		return(luaL_error(lua, "this script already has a timer named '%s'", name.c_str()));
	}

	lua_pushvalue(lua, 2);
	handler.Function = luaL_ref(lua, LUA_REGISTRYINDEX);
	impl.Handlers.push_back(std::move(handler));
	return(0);
}


int Api_After(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	if (impl.IsLoading) {
		return(luaL_error(lua, "after() can't be used while scripts load; use on(\"match_start\", ...)"));
	}
	lua_Integer const frames = luaL_checkinteger(lua, 1);
	luaL_argcheck(lua, frames >= 1 && frames <= MAX_TIMER_FRAMES, 1, "the delay must be 1 to 10000000 frames");
	std::string const name = luaL_checkstring(lua, 2);
	int const script = Upvalue_Script(lua);

	ImplType::TimerType timer;
	impl.Charge(lua, 10 + std::int64_t(impl.Handlers.size()));
	timer.Handler = Find_Timer(impl, script, Timer_Name(impl, script, name));
	if (timer.Handler < 0) {
		return(luaL_error(lua, "this script has no timer named '%s'", name.c_str()));
	}
	timer.Data = To_Value(lua, 3);
	if (int(impl.Timers.size()) >= impl.Limits.Timers) {
		return(luaL_error(lua, "more than %d timers are waiting", impl.Limits.Timers));
	}

	std::int64_t const id = impl.NextTimer++;
	impl.Timers.emplace(ImplType::TimerKey(impl.Host.Frame() + frames, id), std::move(timer));
	lua_pushinteger(lua, id);
	return(1);
}


int Api_Cancel(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	lua_Integer const id = luaL_checkinteger(lua, 1);
	impl.Charge(lua, 5 + std::int64_t(impl.Timers.size()));
	bool isfound = false;
	for (auto timer = impl.Timers.begin(); timer != impl.Timers.end(); ++timer) {
		if (timer->first.second == id && impl.Handlers[timer->second.Handler].Script == Upvalue_Script(lua)) {
			impl.Timers.erase(timer);
			isfound = true;
			break;
		}
	}
	lua_pushboolean(lua, isfound);
	return(1);
}


int Api_Random(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	if (impl.IsLoading) {
		return(luaL_error(lua, "random() can't be used while scripts load; use on(\"match_start\", ...)"));
	}
	int const low = Check_Int(lua, 1);
	int const high = Check_Int(lua, 2);
	luaL_argcheck(lua, low <= high, 2, "the highest value is below the lowest");
	impl.Charge(lua, 5);
	lua_pushinteger(lua, impl.Host.Random(low, high));
	return(1);
}


int Api_Print(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, 200);
	std::string text = impl.Scripts[Upvalue_Script(lua)].Name + ":";
	int const count = lua_gettop(lua);
	for (int index = 1; index <= count; index++) {
		std::size_t size = 0;
		char const * const part = luaL_tolstring(lua, index, &size);
		text += " ";
		text.append(part, size);
		lua_pop(lua, 1);
	}
	impl.Host.Log(text);
	return(0);
}


// ---- game and world ----

int Game_Object(lua_State * lua)
{
	Push_Handle(lua, OBJECT_TYPE, Check_Int(lua, 1));
	return(1);
}


int Game_House(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	int const id = Check_Int(lua, 1);
	impl.Charge(lua, 10);
	std::vector<int> const houses = impl.Host.Houses();
	if (std::find(houses.begin(), houses.end(), id) == houses.end()) {
		lua_pushnil(lua);
	} else {
		Push_Handle(lua, HOUSE_TYPE, id);
	}
	return(1);
}


int Game_Houses(lua_State * lua)
{
	return(Push_Handles(lua, HOUSE_TYPE, ImplType::From(lua).Host.Houses()));
}


int Game_Frame(lua_State * lua)
{
	lua_pushinteger(lua, ImplType::From(lua).Host.Frame());
	return(1);
}


int World_Spawn(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	std::string const type = luaL_checkstring(lua, 1);
	luaL_checktype(lua, 2, LUA_TTABLE);
	lua_getfield(lua, 2, "house");
	if (luaL_testudata(lua, -1, HOUSE_TYPE) == nullptr) {
		return(luaL_error(lua, "world.spawn needs a house"));
	}
	int const house = Check_House(lua, -1);
	lua_getfield(lua, 2, "cell");
	CellType const cell = Check_Cell(lua, -1);

	impl.Begin_Change(lua, "spawn " + type + " " + std::to_string(house) + " " + Cell_Text(cell));
	int const id = impl.Host.Spawn(type, house, cell);
	if (id == 0) {
		lua_pushnil(lua);
	} else {
		Push_Handle(lua, OBJECT_TYPE, id);
	}
	return(1);
}


int World_Objects_Near(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	CellType const cell = Check_Cell(lua, 1);
	int const radius = Check_Int(lua, 2);
	luaL_argcheck(lua, radius >= 0 && radius <= 512, 2, "the radius must be 0 to 512 cells");

	bool hashouse = false;
	int house = 0;
	std::string type;
	if (!lua_isnoneornil(lua, 3)) {
		luaL_checktype(lua, 3, LUA_TTABLE);
		if (lua_getfield(lua, 3, "house") != LUA_TNIL) {
			hashouse = true;
			house = Check_House(lua, -1);
		}
		if (lua_getfield(lua, 3, "type") != LUA_TNIL) {
			type = luaL_checkstring(lua, -1);
		}
		lua_pop(lua, 2);
	}

	impl.Charge(lua, 100);
	std::vector<int> ids = impl.Host.Objects_Near(cell, radius);
	impl.Charge(lua, std::int64_t(ids.size()) * 2);
	std::erase_if(ids, [&](int id) {
		return((hashouse && impl.Host.Object_House(id) != house) || (!type.empty() && impl.Host.Object_Type(id) != type));
	});
	return(Push_Handles(lua, OBJECT_TYPE, std::move(ids)));
}


// Works while the script loads, so that a script for a newer game stops the match with a clear
// message instead of an error halfway.
int Game_Require_Version(lua_State * lua)
{
	int const version = Check_Int(lua, 1);
	if (version > API_VERSION) {
		return(luaL_error(lua, "this script needs version %d of the script functions, and this game has version %d", version, API_VERSION));
	}
	return(0);
}


constexpr luaL_Reg GAME_FUNCTIONS[] = {
	{"frame", Game_Frame},
	{"house", Game_House},
	{"houses", Game_Houses},
	{"object", Game_Object},
	{"require_version", Game_Require_Version},
	{nullptr, nullptr},
};

constexpr luaL_Reg WORLD_FUNCTIONS[] = {
	{"objects_near", World_Objects_Near},
	{"spawn", World_Spawn},
	{nullptr, nullptr},
};


// Globals are not saved, so a script may set them only while it loads. Upvalue: the table
// that holds them.
int Globals_Newindex(lua_State * lua)
{
	if (lua_type(lua, 2) == LUA_TSTRING && std::strcmp(lua_tostring(lua, 2), "state") == 0) {
		return(luaL_error(lua, "state can't be replaced; set its fields instead, such as state.count = 0"));
	}
	if (!ImplType::From(lua).IsLoading) {
		return(luaL_error(lua, "global '%s' can't change during a match, because it isn't saved; use state or local",
			lua_type(lua, 2) == LUA_TSTRING ? lua_tostring(lua, 2) : "?"));
	}
	lua_settop(lua, 3);
	lua_rawset(lua, lua_upvalueindex(1));
	return(0);
}


void Hide_Metatable(lua_State * lua)
{
	lua_pushboolean(lua, 0);
	lua_setfield(lua, -2, "__metatable");
}

}


void Create_Handle_Type(lua_State * lua, char const * type, luaL_Reg const * methods, luaL_Reg const * fields)
{
	luaL_newmetatable(lua, type);

	lua_pushstring(lua, type);
	lua_newtable(lua);
	luaL_setfuncs(lua, methods, 0);
	lua_newtable(lua);
	if (fields != nullptr) {
		luaL_setfuncs(lua, fields, 0);
	}
	lua_pushcclosure(lua, Handle_Index, 3);
	lua_setfield(lua, -2, "__index");

	luaL_Reg const functions[] = {
		{"__eq", Handle_Equal},
		{"__tostring", Handle_Text},
		{nullptr, nullptr},
	};
	lua_pushstring(lua, type);
	luaL_setfuncs(lua, functions, 1);

	Hide_Metatable(lua);
	lua_pop(lua, 1);
}


void Add_Methods(lua_State * lua, char const * type, luaL_Reg const * methods)
{
	luaL_getmetatable(lua, type);
	lua_getfield(lua, -1, "__index");
	if (!lua_istable(lua, -1)) {
		lua_getupvalue(lua, -1, 2);
		lua_remove(lua, -2);
	}
	luaL_setfuncs(lua, methods, 0);
	lua_pop(lua, 2);
}


namespace {

void Set_Newindex(lua_State * lua, char const * type, lua_CFunction function)
{
	luaL_getmetatable(lua, type);
	lua_pushcfunction(lua, function);
	lua_setfield(lua, -2, "__newindex");
	lua_pop(lua, 1);
}


void Create_Types(lua_State * lua)
{
	Create_Handle_Type(lua, OBJECT_TYPE, OBJECT_METHODS, OBJECT_FIELDS);
	Create_Handle_Type(lua, HOUSE_TYPE, HOUSE_METHODS, HOUSE_FIELDS);
	Add_Prompts(lua);
	Set_Newindex(lua, OBJECT_TYPE, Object_Newindex);
	Set_Newindex(lua, HOUSE_TYPE, House_Newindex);
	Create_Handle_Type(lua, SUBSCRIPTION_TYPE, SUBSCRIPTION_METHODS);

	luaL_newmetatable(lua, CELL_TYPE);
	lua_newtable(lua);
	lua_setfield(lua, -2, "__index");
	Hide_Metatable(lua);
	lua_pop(lua, 1);

	luaL_newmetatable(lua, STATE_TYPE);
	luaL_Reg const functions[] = {
		{"__index", State_Index},
		{"__newindex", State_Newindex},
		{"__len", State_Len},
		{"__eq", State_Equal},
		{"__gc", State_Collect},
		{nullptr, nullptr},
	};
	luaL_setfuncs(lua, functions, 0);
	Hide_Metatable(lua);
	lua_pop(lua, 1);

	luaL_newmetatable(lua, DECISION_TYPE);
	lua_newtable(lua);
	luaL_setfuncs(lua, DECISION_METHODS, 0);
	lua_setfield(lua, -2, "__index");
	Hide_Metatable(lua);
	lua_pop(lua, 1);
}

}


TablePtr * Test_State(lua_State * lua, int index)
{
	StateType * const state = static_cast<StateType *>(luaL_testudata(lua, index, STATE_TYPE));
	return(state != nullptr ? &state->Table : nullptr);
}


void Push_State(lua_State * lua, TablePtr const & table)
{
	void * const memory = lua_newuserdatauv(lua, sizeof(StateType), 0);
	new (memory) StateType{table};
	luaL_setmetatable(lua, STATE_TYPE);
}


KeyType To_Key(lua_State * lua, int index)
{
	switch (lua_type(lua, index)) {
		case LUA_TBOOLEAN:
			return(KeyType(lua_toboolean(lua, index) != 0));

		case LUA_TSTRING: {
			std::size_t size = 0;
			char const * const text = lua_tolstring(lua, index, &size);
			return(KeyType(std::string(text, size)));
		}

		case LUA_TNUMBER:
			if (lua_isinteger(lua, index) != 0) {
				return(KeyType(std::int64_t(lua_tointeger(lua, index))));
			}
			break;

		default:
			break;
	}
	luaL_error(lua, "a key in state must be a whole number, text, true or false");
	return(KeyType());
}


ValueType To_Value(lua_State * lua, int index, int depth)
{
	ImplType & impl = ImplType::From(lua);
	index = lua_absindex(lua, index);
	if (depth > MAX_TABLE_DEPTH - 1) {
		luaL_error(lua, "tables are nested too deeply to save, or a table contains itself");
	}

	int const type = lua_type(lua, index);
	switch (type) {
		case LUA_TNONE:
		case LUA_TNIL:
			return(ValueType());

		case LUA_TBOOLEAN:
			return(ValueType(lua_toboolean(lua, index) != 0));

		case LUA_TSTRING: {
			std::size_t size = 0;
			char const * const text = lua_tolstring(lua, index, &size);
			impl.Charge(lua, std::int64_t(size) / 32);
			return(ValueType(std::string(text, size)));
		}

		case LUA_TNUMBER:
			if (lua_isinteger(lua, index) == 0) {
				luaL_error(lua, "only whole numbers can be saved; divide with // or use math.floor");
			}
			return(ValueType(std::int64_t(lua_tointeger(lua, index))));

		default:
			break;
	}

	if (type != LUA_TTABLE && Test_State(lua, index) == nullptr) {
		if (luaL_testudata(lua, index, OBJECT_TYPE) != nullptr || luaL_testudata(lua, index, HOUSE_TYPE) != nullptr) {
			luaL_error(lua, "an object or house can't be saved; save its .id instead");
		}
		luaL_error(lua, "a %s can't be saved", luaL_typename(lua, index));
	}
	if (type == LUA_TTABLE && lua_getmetatable(lua, index) != 0) {
		luaL_getmetatable(lua, CELL_TYPE);
		if (lua_rawequal(lua, -1, -2) == 0) {
			luaL_error(lua, "a table with a metatable can't be saved");
		}
		lua_pop(lua, 2);
	}

	luaL_checkstack(lua, 4, "tables are nested too deeply");
	TablePtr const table = std::make_shared<TableClass>();
	for (KeyType const & key : Sorted_Keys(lua, index)) {
		Push_Key(lua, key);
		lua_gettable(lua, index);
		table->Set(key, To_Value(lua, -1, depth + 1));
		lua_pop(lua, 1);
	}
	return(ValueType(table));
}


void Push_Key(lua_State * lua, KeyType const & key)
{
	std::visit([lua](auto const & item) {
		using ItemType = std::decay_t<decltype(item)>;
		if constexpr (std::is_same_v<ItemType, bool>) {
			lua_pushboolean(lua, item);
		} else if constexpr (std::is_same_v<ItemType, std::int64_t>) {
			lua_pushinteger(lua, item);
		} else {
			lua_pushlstring(lua, item.data(), item.size());
		}
	}, key);
}


/// <summary>
/// Pushes the value as ordinary Lua data. Changing a table that this pushes does not change
/// the original.
/// </summary>
void Push_Copy(lua_State * lua, ValueType const & value)
{
	if (bool const * const flag = std::get_if<bool>(&value)) {
		lua_pushboolean(lua, *flag);
	} else if (std::int64_t const * const number = std::get_if<std::int64_t>(&value)) {
		lua_pushinteger(lua, *number);
	} else if (std::string const * const text = std::get_if<std::string>(&value)) {
		lua_pushlstring(lua, text->data(), text->size());
	} else if (TablePtr const * const table = std::get_if<TablePtr>(&value)) {
		luaL_checkstack(lua, 4, "tables are nested too deeply");
		lua_newtable(lua);
		for (auto const & [key, entry] : (*table)->Entries()) {
			Push_Key(lua, key);
			Push_Copy(lua, entry);
			lua_rawset(lua, -3);
		}
	} else {
		lua_pushnil(lua);
	}
}


/// <summary>
/// Pushes a new table with the event's fields. Every handler gets its own, so one handler
/// cannot change what the next one sees.
/// </summary>
void Push_Event(lua_State * lua, EventType const & event)
{
	lua_createtable(lua, 0, int(event.Fields.size()));
	for (auto const & [name, field] : event.Fields) {
		if (std::int64_t const * const number = std::get_if<std::int64_t>(&field)) {
			lua_pushinteger(lua, *number);
		} else if (std::string const * const text = std::get_if<std::string>(&field)) {
			lua_pushlstring(lua, text->data(), text->size());
		} else if (ObjectType const * const object = std::get_if<ObjectType>(&field)) {
			Push_Handle(lua, OBJECT_TYPE, object->ID);
		} else if (HouseType const * const house = std::get_if<HouseType>(&field)) {
			Push_Handle(lua, HOUSE_TYPE, house->ID);
		} else {
			Push_Cell(lua, std::get<CellType>(field));
		}
		lua_setfield(lua, -2, name.c_str());
	}
	if (Is_Decision(event.Kind)) {
		luaL_setmetatable(lua, DECISION_TYPE);
	}

	// The object is gone, so its handle can no longer reach the data.
	if (event.Kind == EventKind::DESTROYED || event.Kind == EventKind::SOLD) {
		ImplType::DataType const & data = Current_Script(lua).ObjectData;
		auto const entry = data.find(Destroyed_ID(event));
		if (entry != data.end()) {
			Push_State(lua, entry->second);
		} else {
			lua_newtable(lua);
		}
		lua_setfield(lua, -2, "data");
	}
}


void Push_Globals(lua_State * lua, int script)
{
	lua_newtable(lua);

	lua_newtable(lua);
	lua_newtable(lua);
	Add_Libraries(lua);
	Add_Api(lua, script);

	lua_pushvalue(lua, -1);
	lua_setfield(lua, -3, "__index");
	lua_pushcclosure(lua, Globals_Newindex, 1);
	lua_setfield(lua, -2, "__newindex");
	Hide_Metatable(lua);
	lua_setmetatable(lua, -2);
}


/// <summary>
/// Adds the game functions to the table on top of the stack.
/// </summary>
void Add_Api(lua_State * lua, int script)
{
	if (luaL_getmetatable(lua, STATE_TYPE) == LUA_TNIL) {
		Create_Types(lua);
		ImplType::From(lua).Host.Add_Types(lua);
	}
	lua_pop(lua, 1);

	luaL_Reg const functions[] = {
		{"after", Api_After},
		{"cancel", Api_Cancel},
		{"on", Api_On},
		{"print", Api_Print},
		{"random", Api_Random},
		{"timer", Api_Timer},
		{nullptr, nullptr},
	};
	lua_pushinteger(lua, script);
	luaL_setfuncs(lua, functions, 1);

	luaL_newlib(lua, GAME_FUNCTIONS);
	lua_pushinteger(lua, API_VERSION);
	lua_setfield(lua, -2, "api_version");
	lua_setfield(lua, -2, "game");
	luaL_newlib(lua, WORLD_FUNCTIONS);
	Add_Area_Functions(lua);
	lua_setfield(lua, -2, "world");
	Push_State(lua, ImplType::From(lua).Scripts[script].State);
	lua_setfield(lua, -2, "state");
	ImplType::From(lua).Host.Add_Functions(lua);
}

}
