/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The runtime's private parts, shared by scriptruntime.cpp, scriptapi.cpp and scriptlib.cpp.

#pragma once

#include "script/scriptruntime.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Script
{
	class RuntimeClass::ImplClass
	{
		public:
			using DataType = std::map<int, TablePtr>;

			struct ScriptType
			{
				std::string Name;
				TablePtr State;

				// What the script keeps in object.data and house.data, by ID.
				DataType ObjectData;
				DataType HouseData;

				int Globals = LUA_NOREF;
				std::int64_t Instructions = 0;
			};

			// A function that a script registered with on() or timer(). Its index in Handlers
			// is the same after a reload, because scripts register only while they load.
			struct HandlerType
			{
				int Script = 0;
				bool IsTimer = false;
				EventKind Kind = EventKind::COUNT;
				std::string Name;
				lua_Integer Priority = 0;
				int Function = LUA_NOREF;
				bool IsOff = false;
				int Failures = 0;
			};

			struct TimerType
			{
				int Handler = 0;
				ValueType Data;
			};
			using TimerKey = std::pair<std::int64_t, std::int64_t>;

			struct CallType
			{
				int Frame = 0;
				int Script = 0;
				int Line = 0;
				std::string Text;
			};

			struct AnswerType
			{
				std::string ID;
				std::string Text;
			};

			// Only the first question of each house is open. The rest wait for it.
			struct QuestionType
			{
				int Script = 0;
				int House = 0;
				std::string ID;
				std::string Text;
				std::vector<AnswerType> Answers;
				int Default = 0;

				// The time limit, or zero, and the frame it ends in, which is zero until the
				// question opens.
				int Frames = 0;
				std::int64_t Due = 0;
			};

			struct ButtonType
			{
				int Script = 0;
				int House = 0;
				std::string ID;
				std::string Text;
				std::string Tip;
				bool IsEnabled = true;
				bool HasTarget = false;

				// Set until the next frame, so that a player cannot fill the event queue.
				bool IsPressed = false;
			};

			struct PromptsType
			{
				int Next = 1;
				std::map<int, QuestionType> Questions;
				std::map<int, ButtonType> Buttons;
			};

			// A rectangle between two cells, or a circle around From when Radius is not negative.
			struct AreaType
			{
				CellType From;
				CellType To;
				int Radius = -1;

				// The units inside at the last check and the house that owned each.
				std::map<int, int> Units;
			};
			using AreaKey = std::pair<int, std::string>;

			struct WatchesType
			{
				std::set<int> LowPower;
				std::map<AreaKey, AreaType> Areas;
			};

			struct ModifiersType
			{
				// Unset for an event without a number, which a handler can only cancel.
				bool HasAmount = false;

				// Set for an event that lets a handler choose what happens.
				bool HasChoice = false;
				std::int64_t Add = 0;
				std::int64_t Percent = 0;
				bool IsCanceled = false;
				std::string Reason;
				std::string Choice;
			};

			ImplClass(HostClass & host, LimitsType const & limits);
			~ImplClass(void);

			static ImplClass & From(lua_State * lua);

			bool Load(std::vector<SourceType> const & sources, std::string & error);
			void Run_Frame(void);
			DecisionType Decide(EventType const & event, int amount);
			void Queue_Event(EventType event);
			void Move_Object_Data(int from, int to);
			void Save(std::vector<std::uint8_t> & bytes) const;
			bool Restore(std::span<std::uint8_t const> bytes, std::string & error);
			std::uint32_t Checksum(int frame) const;
			void Stop(std::string const & reason);
			bool Press(int house, int number, int answer);
			PanelType Panel(int house) const;
			void Describe_Prompts(std::vector<std::string> & lines) const;
			void Describe_Watches(std::vector<std::string> & lines) const;

			// Counts work that the instruction hook does not see. Raises a Lua error at the limit.
			void Charge(lua_State * lua, std::int64_t instructions);

			// Records a call that changes the game. Raises a Lua error inside a before_ handler.
			void Begin_Change(lua_State * lua, std::string const & text);

			HostClass & Host;
			LimitsType const Limits;
			lua_State * Lua = nullptr;
			std::size_t MemoryUsed = 0;
			std::string StopReason;

			std::vector<ScriptType> Scripts;
			std::vector<FileType> Files;
			std::vector<HandlerType> Handlers;
			std::array<std::vector<int>, std::size_t(EventKind::COUNT)> Order;

			std::deque<EventType> Events;
			std::map<TimerKey, TimerType> Timers;
			std::int64_t NextTimer = 1;
			int StateCount = 0;

			// By number, which also gives the order in which they were made.
			std::map<int, QuestionType> Questions;
			std::map<int, ButtonType> Buttons;
			int NextPrompt = 1;

			std::map<AreaKey, AreaType> Areas;
			std::set<int> LowPower;

			bool IsLoading = false;
			int CurrentScript = -1;
			int InlineDepth = 0;
			ModifiersType * Modifiers = nullptr;

			std::int64_t Used = 0;
			std::int64_t UsedLimit = 0;
			std::int64_t FrameUsed = 0;
			std::int64_t LastFrameUsed = 0;

			std::uint64_t CallHash = HashClass().Value();
			std::deque<CallType> Calls;

		private:
			struct JobType;

			static void * Allocate(void * user, void * block, std::size_t oldsize, std::size_t newsize);
			static void Count_Hook(lua_State * lua, lua_Debug * activation);
			static int Load_Protected(lua_State * lua);
			static int Handler_Protected(lua_State * lua);

			bool Run_Protected(lua_CFunction function, JobType & job, int script, std::int64_t limit);
			bool Run_Handler(int handler, EventType const * event, ValueType const * data);
			bool Is_Runnable(int handler) const;
			void Remove_Data(TablePtr const & table);
			void Remove_Dead_Data(void);
			void Add_Call(int script, int line, std::string const & text);
			void Answer(int number, int answer, char const * by);
			void Update_Prompts(void);
			void Save_Prompts(WriterClass & writer) const;
			void Load_Prompts(ReaderClass & reader, PromptsType & prompts) const;
			void Queue_Area(EventKind kind, AreaKey const & key, int unit, int house);
			void Update_Areas(void);
			void Update_Power(void);
			void Save_Watches(WriterClass & writer) const;
			void Load_Watches(ReaderClass & reader, WatchesType & watches) const;
			std::string Busiest_Script(void) const;
	};

	using ImplType = RuntimeClass::ImplClass;

	char const * Event_Name(EventKind kind);

	// Tells if handlers of this event run at once and decide something.
	bool Is_Decision(EventKind kind);

	// The ID of the object that a destroyed or sold event is about, or 0 for any other event.
	int Destroyed_ID(EventType const & event);

	// Reads the keys of the table at the index in key order. Raises a Lua error when a key is
	// not a whole number, text, true or false. Charges for the table before looking at it, so
	// a failure costs the same on every machine.
	std::vector<KeyType> Sorted_Keys(lua_State * lua, int index);

	// Copies the value at the index out of Lua, or raises a Lua error naming what cannot be saved.
	ValueType To_Value(lua_State * lua, int index, int depth = 0);
	KeyType To_Key(lua_State * lua, int index);

	void Push_Key(lua_State * lua, KeyType const & key);
	void Push_Copy(lua_State * lua, ValueType const & value);
	void Push_State(lua_State * lua, TablePtr const & table);
	TablePtr * Test_State(lua_State * lua, int index);
	void Push_Event(lua_State * lua, EventType const & event);

	// Creates the metatables that every script shares.
	void Open_Shared(lua_State * lua);

	// Pushes the table of functions and values that one script starts with.
	void Push_Globals(lua_State * lua, int script);
	void Add_Libraries(lua_State * lua);
	void Add_Api(lua_State * lua, int script);

	// Adds the house methods for questions and buttons.
	void Add_Prompts(lua_State * lua);

	// Adds the functions for areas to the table on top of the stack.
	void Add_Area_Functions(lua_State * lua);
}
