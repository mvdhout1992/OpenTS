/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The part of Lua's own library that scripts get. Anything missing here does not exist for a
// script: files, the clock, loading code, coroutines, catching errors, and the text pattern
// functions, whose running time the instruction limit cannot bound.

#include "script/scriptimpl.h"

#include <algorithm>
#include <limits>
#include <string_view>

namespace Script
{

namespace {

constexpr std::int64_t BYTES_PER_INSTRUCTION = 32;


ImplType & Charge(lua_State * lua, std::int64_t instructions)
{
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, instructions);
	return(impl);
}


std::string_view Check_Text(lua_State * lua, int index)
{
	std::size_t size = 0;
	char const * const text = luaL_checklstring(lua, index, &size);
	Charge(lua, std::int64_t(size) / BYTES_PER_INSTRUCTION);
	return(std::string_view(text, size));
}


// Runs one of Lua's own functions after charging for the text and values it was given.
template<lua_CFunction & FUNCTION>
int Charged_By_Arguments(lua_State * lua)
{
	std::int64_t cost = lua_gettop(lua);
	for (int index = 1; index <= lua_gettop(lua); index++) {
		if (lua_type(lua, index) == LUA_TSTRING) {
			cost += std::int64_t(lua_rawlen(lua, index)) / BYTES_PER_INSTRUCTION;
		}
	}
	Charge(lua, cost);
	return(FUNCTION(lua));
}


// Runs one of Lua's own table functions after charging for the entries it can touch.
template<lua_CFunction & FUNCTION>
int Charged_By_Length(lua_State * lua)
{
	std::int64_t cost = 1;
	if (lua_istable(lua, 1) || Test_State(lua, 1) != nullptr) {
		cost += std::min<lua_Integer>(luaL_len(lua, 1), 1000000000);
	}
	Charge(lua, cost);
	return(FUNCTION(lua));
}


// As above, for insert and remove, which touch one entry unless they are given a position.
template<lua_CFunction & FUNCTION, int PLAIN_ARGUMENTS>
int Charged_By_Position(lua_State * lua)
{
	if (lua_gettop(lua) <= PLAIN_ARGUMENTS) {
		Charge(lua, 1);
		return(FUNCTION(lua));
	}
	return(Charged_By_Length<FUNCTION>(lua));
}


// As above, for concat and unpack, which can be given a range longer than the table.
template<lua_CFunction & FUNCTION, int FIRST>
int Charged_By_Range(lua_State * lua)
{
	lua_Integer const first = luaL_optinteger(lua, FIRST, 1);
	lua_Integer const last = lua_isnoneornil(lua, FIRST + 1) ? luaL_len(lua, 1) : luaL_checkinteger(lua, FIRST + 1);
	if (last >= first) {
		lua_Unsigned const count = lua_Unsigned(last) - lua_Unsigned(first);
		Charge(lua, std::int64_t(std::min<lua_Unsigned>(count, 1000000000)) + 1);
	}
	return(FUNCTION(lua));
}


lua_CFunction TableConcat, TableInsert, TablePack, TableRemove, TableUnpack;
lua_CFunction StringByte, StringChar, StringFormat, StringLen, StringReverse, StringSub;
lua_CFunction BaseSelect;


// Whether the value at one position of the list belongs before the value at another. The stack
// holds the table, the script's own comparison or nil, and the list.
bool Is_Before(lua_State * lua, lua_Integer left, lua_Integer right)
{
	bool const hasfunction = !lua_isnil(lua, 2);
	if (hasfunction) {
		lua_pushvalue(lua, 2);
	}
	lua_rawgeti(lua, 3, left);
	lua_rawgeti(lua, 3, right);
	if (!hasfunction) {
		bool const isbefore = lua_compare(lua, -2, -1, LUA_OPLT) != 0;
		lua_pop(lua, 2);
		return(isbefore);
	}
	lua_call(lua, 2, 1);
	bool const isbefore = lua_toboolean(lua, -1) != 0;
	lua_pop(lua, 1);
	return(isbefore);
}


/// <summary>
/// Sorts a list in place. Equal values keep their order, the number of comparisons stays within
/// what is charged for whatever the list holds, and a failed comparison leaves the list as it was.
/// </summary>
int Table_Sort(lua_State * lua)
{
	std::int64_t const count = luaL_len(lua, 1);
	luaL_argcheck(lua, count < std::numeric_limits<int>::max(), 1, "the list is too long");
	if (!lua_isnoneornil(lua, 2)) {
		luaL_checktype(lua, 2, LUA_TFUNCTION);
	}
	lua_settop(lua, 2);
	std::int64_t steps = 1;
	while ((std::int64_t(1) << steps) < count) {
		steps++;
	}
	Charge(lua, count * steps);
	if (count < 2) {
		return(0);
	}

	lua_createtable(lua, int(count), 0);
	std::size_t const size = std::size_t(count);
	std::vector<lua_Integer> order(size);
	for (std::size_t index = 0; index < size; index++) {
		order[index] = lua_Integer(index) + 1;
		lua_geti(lua, 1, order[index]);
		lua_rawseti(lua, 3, order[index]);
	}

	std::vector<lua_Integer> merged(size);
	for (std::size_t width = 1; width < size; width *= 2) {
		for (std::size_t first = 0; first < size; first += 2 * width) {
			std::size_t const middle = std::min(first + width, size);
			std::size_t const last = std::min(first + 2 * width, size);
			std::size_t left = first;
			std::size_t right = middle;
			std::size_t place = first;
			if (right < last && Is_Before(lua, order[right], order[right - 1])) {
				while (left < middle && right < last) {
					bool const isright = Is_Before(lua, order[right], order[left]);
					merged[place++] = isright ? order[right++] : order[left++];
				}
			}
			while (left < middle) {
				merged[place++] = order[left++];
			}
			while (right < last) {
				merged[place++] = order[right++];
			}
		}
		order.swap(merged);
	}

	for (std::size_t index = 0; index < size; index++) {
		lua_rawgeti(lua, 3, order[index]);
		lua_seti(lua, 1, lua_Integer(index) + 1);
	}
	return(0);
}


// find(text, part, start) looks for the exact text. It has no patterns, so a fourth
// argument is refused rather than ignored.
int String_Find(lua_State * lua)
{
	std::string_view const text = Check_Text(lua, 1);
	std::string_view const part = Check_Text(lua, 2);
	lua_Integer start = luaL_optinteger(lua, 3, 1);
	luaL_argcheck(lua, lua_isnoneornil(lua, 4) || lua_toboolean(lua, 4), 4, "patterns are not available");
	if (start < 0) {
		start = std::max<lua_Integer>(lua_Integer(text.size()) + start + 1, 1);
	} else if (start == 0) {
		start = 1;
	}
	if (start > lua_Integer(text.size()) + 1) {
		lua_pushnil(lua);
		return(1);
	}

	// A repetitive text can make the search compare the whole part at every position.
	Charge(lua, std::int64_t(text.size()) * std::int64_t(std::max<std::size_t>(part.size(), 1)) / BYTES_PER_INSTRUCTION);
	std::size_t const found = text.find(part, std::size_t(start - 1));
	if (found == std::string_view::npos) {
		lua_pushnil(lua);
		return(1);
	}
	lua_pushinteger(lua, lua_Integer(found) + 1);
	lua_pushinteger(lua, lua_Integer(found + part.size()));
	return(2);
}


// Changes the case of A to Z only. The C runtime's version follows the machine's locale.
template<char LOW, char HIGH>
int String_Case(lua_State * lua)
{
	std::string text(Check_Text(lua, 1));
	for (char & letter : text) {
		if (letter >= LOW && letter <= HIGH) {
			letter = char(letter ^ 0x20);
		}
	}
	lua_pushlstring(lua, text.data(), text.size());
	return(1);
}


int String_Rep(lua_State * lua)
{
	std::string_view const text = Check_Text(lua, 1);
	lua_Integer const count = std::max<lua_Integer>(luaL_checkinteger(lua, 2), 0);
	std::size_t separatorsize = 0;
	char const * const separator = luaL_optlstring(lua, 3, "", &separatorsize);
	std::size_t const step = text.size() + separatorsize;
	if (step != 0 && count > lua_Integer(OPENTS_LUA_MAXSTRING / step) + 1) {
		return(luaL_error(lua, "text is longer than %d bytes", OPENTS_LUA_MAXSTRING));
	}

	std::string result;
	if (step != 0) {
		Charge(lua, count * std::int64_t(step) / BYTES_PER_INSTRUCTION);
		for (lua_Integer index = 0; index < count; index++) {
			result.append(text);
			if (index + 1 < count) {
				result.append(separator, separatorsize);
			}
		}
	}
	lua_pushlstring(lua, result.data(), result.size());
	return(1);
}


// Visits the keys that the table had when the loop started, in key order. Upvalues: the
// table, the list of keys, and the position in the list.
int Pairs_Next(lua_State * lua)
{
	lua_Integer position = lua_tointeger(lua, lua_upvalueindex(3));
	lua_Integer const count = lua_Integer(lua_rawlen(lua, lua_upvalueindex(2)));
	while (position < count) {
		position++;
		lua_settop(lua, 0);
		lua_rawgeti(lua, lua_upvalueindex(2), position);
		lua_pushvalue(lua, 1);
		lua_gettable(lua, lua_upvalueindex(1));
		if (!lua_isnil(lua, 2)) {
			lua_pushinteger(lua, position);
			lua_replace(lua, lua_upvalueindex(3));
			return(2);
		}
	}
	lua_pushinteger(lua, position);
	lua_replace(lua, lua_upvalueindex(3));
	lua_pushnil(lua);
	return(1);
}


int Base_Pairs(lua_State * lua)
{
	std::vector<KeyType> const keys = Sorted_Keys(lua, 1);
	lua_pushvalue(lua, 1);
	lua_createtable(lua, int(keys.size()), 0);
	for (std::size_t index = 0; index < keys.size(); index++) {
		Push_Key(lua, keys[index]);
		lua_rawseti(lua, -2, lua_Integer(index) + 1);
	}
	lua_pushinteger(lua, 0);
	lua_pushcclosure(lua, Pairs_Next, 3);
	return(1);
}


int Base_Type(lua_State * lua)
{
	luaL_checkany(lua, 1);
	lua_pushstring(lua, Test_State(lua, 1) != nullptr ? "table" : luaL_typename(lua, 1));
	return(1);
}


// __gc would run a script at a moment that depends on memory use.
int Base_Setmetatable(lua_State * lua)
{
	luaL_checktype(lua, 1, LUA_TTABLE);
	luaL_argexpected(lua, lua_isnil(lua, 2) || lua_istable(lua, 2), 2, "nil or table");
	if (luaL_getmetafield(lua, 1, "__metatable") != LUA_TNIL) {
		return(luaL_error(lua, "this table's metatable is protected"));
	}
	if (lua_istable(lua, 2)) {
		for (char const * const name : {"__gc", "__mode"}) {
			lua_pushstring(lua, name);
			if (lua_rawget(lua, 2) != LUA_TNIL) {
				return(luaL_error(lua, "%s is not available", name));
			}
			lua_pop(lua, 1);
		}
	}
	lua_settop(lua, 2);
	lua_setmetatable(lua, 1);
	return(1);
}


lua_CFunction Fetch(lua_State * lua, char const * name)
{
	lua_getfield(lua, -1, name);
	lua_CFunction const function = lua_tocfunction(lua, -1);
	lua_pop(lua, 1);
	if (function == nullptr) {
		luaL_error(lua, "Lua has no function named %s", name);
	}
	return(function);
}


constexpr luaL_Reg STRING_FUNCTIONS[] = {
	{"byte", Charged_By_Arguments<StringByte>},
	{"char", Charged_By_Arguments<StringChar>},
	{"find", String_Find},
	{"format", Charged_By_Arguments<StringFormat>},
	{"len", Charged_By_Arguments<StringLen>},
	{"lower", String_Case<'A', 'Z'>},
	{"rep", String_Rep},
	{"reverse", Charged_By_Arguments<StringReverse>},
	{"sub", Charged_By_Arguments<StringSub>},
	{"upper", String_Case<'a', 'z'>},
	{nullptr, nullptr},
};

constexpr luaL_Reg TABLE_FUNCTIONS[] = {
	{"concat", Charged_By_Range<TableConcat, 3>},
	{"insert", Charged_By_Position<TableInsert, 2>},
	{"pack", Charged_By_Arguments<TablePack>},
	{"remove", Charged_By_Position<TableRemove, 1>},
	{"sort", Table_Sort},
	{"unpack", Charged_By_Range<TableUnpack, 2>},
	{nullptr, nullptr},
};

constexpr char const * BASE_NAMES[] = {"assert", "error", "getmetatable", "ipairs", "tonumber", "tostring"};

constexpr char const * MATH_NAMES[] = {
	"abs", "ceil", "floor", "max", "maxinteger", "min", "mininteger", "tointeger", "type", "ult",
};

// The registry key of the table that holds Lua's own libraries.
constexpr char const * LIBRARIES = "OpenTS.Libraries";

}


/// <summary>
/// Reads the keys of a table in key order.
/// </summary>
std::vector<KeyType> Sorted_Keys(lua_State * lua, int index)
{
	index = lua_absindex(lua, index);
	std::vector<KeyType> keys;

	if (TablePtr const * const state = Test_State(lua, index)) {
		Charge(lua, std::int64_t((*state)->Entries().size()));
		for (auto const & entry : (*state)->Entries()) {
			keys.push_back(entry.first);
		}
		return(keys);
	}

	luaL_checktype(lua, index, LUA_TTABLE);

	// Lua visits entries in an order that can differ between machines when a key is an
	// object, so nothing here may depend on that order until every key is known to be good.
	std::int64_t count = 0;
	bool isgood = true;
	lua_pushnil(lua);
	while (lua_next(lua, index) != 0) {
		lua_pop(lua, 1);
		count++;
		int const type = lua_type(lua, -1);
		isgood = isgood && (type == LUA_TSTRING || type == LUA_TBOOLEAN || lua_isinteger(lua, -1) != 0);
	}
	Charge(lua, count);
	if (!isgood) {
		luaL_error(lua, "table keys must be whole numbers, text, true or false; use an object's .id as the key");
	}

	keys.reserve(std::size_t(count));
	lua_pushnil(lua);
	while (lua_next(lua, index) != 0) {
		lua_pop(lua, 1);
		keys.push_back(To_Key(lua, -1));
	}
	std::sort(keys.begin(), keys.end());
	return(keys);
}


void Open_Shared(lua_State * lua)
{
	lua_newtable(lua);

	luaL_requiref(lua, "_G", luaopen_base, 0);
	BaseSelect = Fetch(lua, "select");
	lua_setfield(lua, -2, "base");

	luaL_requiref(lua, "math", luaopen_math, 0);
	lua_setfield(lua, -2, "math");

	luaL_requiref(lua, "table", luaopen_table, 0);
	TableConcat = Fetch(lua, "concat");
	TableInsert = Fetch(lua, "insert");
	TablePack = Fetch(lua, "pack");
	TableRemove = Fetch(lua, "remove");
	TableUnpack = Fetch(lua, "unpack");
	lua_pop(lua, 1);

	luaL_requiref(lua, "string", luaopen_string, 0);
	StringByte = Fetch(lua, "byte");
	StringChar = Fetch(lua, "char");
	StringFormat = Fetch(lua, "format");
	StringLen = Fetch(lua, "len");
	StringReverse = Fetch(lua, "reverse");
	StringSub = Fetch(lua, "sub");
	lua_pop(lua, 1);

	lua_setfield(lua, LUA_REGISTRYINDEX, LIBRARIES);

	// Text values share one metatable. Give their methods the same limits, and hide it so
	// that one script cannot change text methods for the others.
	lua_pushliteral(lua, "");
	if (lua_getmetatable(lua, -1) != 0) {
		luaL_newlib(lua, STRING_FUNCTIONS);
		lua_setfield(lua, -2, "__index");
		lua_pushboolean(lua, 0);
		lua_setfield(lua, -2, "__metatable");
		lua_pop(lua, 1);
	}
	lua_pop(lua, 1);
}


/// <summary>
/// Adds the script's own copies of the library tables to the table on top of the stack.
/// </summary>
void Add_Libraries(lua_State * lua)
{
	int const globals = lua_absindex(lua, -1);
	lua_getfield(lua, LUA_REGISTRYINDEX, LIBRARIES);
	int const libraries = lua_gettop(lua);

	lua_getfield(lua, libraries, "base");
	for (char const * const name : BASE_NAMES) {
		lua_getfield(lua, -1, name);
		lua_setfield(lua, globals, name);
	}
	lua_pop(lua, 1);
	lua_pushcfunction(lua, Base_Pairs);
	lua_setfield(lua, globals, "pairs");
	lua_pushcfunction(lua, Charged_By_Arguments<BaseSelect>);
	lua_setfield(lua, globals, "select");
	lua_pushcfunction(lua, Base_Setmetatable);
	lua_setfield(lua, globals, "setmetatable");
	lua_pushcfunction(lua, Base_Type);
	lua_setfield(lua, globals, "type");

	lua_getfield(lua, libraries, "math");
	lua_newtable(lua);
	for (char const * const name : MATH_NAMES) {
		lua_getfield(lua, -2, name);
		lua_setfield(lua, -2, name);
	}
	lua_setfield(lua, globals, "math");
	lua_pop(lua, 1);

	luaL_newlib(lua, STRING_FUNCTIONS);
	lua_setfield(lua, globals, "string");
	luaL_newlib(lua, TABLE_FUNCTIONS);
	lua_setfield(lua, globals, "table");

	lua_settop(lua, globals);
}

}
