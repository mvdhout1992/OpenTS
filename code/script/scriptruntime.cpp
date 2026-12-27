/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "script/scriptimpl.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace Script
{

namespace {

// Small enough that a script cannot do much work between two checks.
constexpr int HOOK_INSTRUCTIONS = 100;

// How often the frame checksum also covers the saved data itself.
constexpr int STATE_CHECK_FRAMES = 64;

constexpr std::size_t RECENT_CALLS = 256;
constexpr int MAX_INLINE_DEPTH = 8;
constexpr char SAVE_MAGIC[4] = {'O', 'T', 'S', 'L'};
constexpr int SAVE_VERSION = 4;

constexpr char const * EVENT_NAMES[] = {
	"match_start",
	"match_loaded",
	"before_damage",
	"damaged",
	"destroyed",
	"created",
	"captured",
	"house_defeated",
	"trigger",
	"answer",
	"button",
	"before_build",
	"production_started",
	"production_finished",
	"production_cancelled",
	"superweapon_fired",
	"crate_taken",
	"before_capture",
	"before_superweapon",
	"before_crate",
	"area_entered",
	"area_left",
	"promoted",
	"entered_transport",
	"left_transport",
	"sold",
	"repaired",
	"power_low",
	"power_restored",
	"alliance_made",
	"alliance_broken",
};
static_assert(std::size(EVENT_NAMES) == std::size_t(EventKind::COUNT));


int Panic(lua_State * lua)
{
	char const * const text = lua_tostring(lua, -1);
	throw std::runtime_error(text != nullptr ? text : "Lua error outside a protected call");
}


void Save_Field(WriterClass & writer, FieldType const & field)
{
	writer.Byte(std::uint8_t(field.index()));
	if (std::int64_t const * const number = std::get_if<std::int64_t>(&field)) {
		writer.Integer(*number);
	} else if (std::string const * const text = std::get_if<std::string>(&field)) {
		writer.Text(*text);
	} else if (ObjectType const * const object = std::get_if<ObjectType>(&field)) {
		writer.Integer(object->ID);
	} else if (HouseType const * const house = std::get_if<HouseType>(&field)) {
		writer.Integer(house->ID);
	} else {
		CellType const cell = std::get<CellType>(field);
		writer.Integer(cell.X);
		writer.Integer(cell.Y);
	}
}


FieldType Load_Field(ReaderClass & reader)
{
	switch (reader.Byte()) {
		case 0:
			return(FieldType(reader.Integer()));

		case 1:
			return(FieldType(reader.Text()));

		case 2:
			return(FieldType(ObjectType{int(reader.Integer(INT_MIN, INT_MAX))}));

		case 3:
			return(FieldType(HouseType{int(reader.Integer(INT_MIN, INT_MAX))}));

		case 4: {
			int const x = int(reader.Integer(INT_MIN, INT_MAX));
			int const y = int(reader.Integer(INT_MIN, INT_MAX));
			return(FieldType(CellType{x, y}));
		}

		default:
			reader.Fail();
			return(FieldType());
	}
}


// Reading data that is not there creates an empty table. Leaving those out keeps a save and
// the checksum the same whether or not a script looked.
void Save_Data(WriterClass & writer, std::map<int, TablePtr> const & data)
{
	writer.Integer(std::count_if(data.begin(), data.end(), [](auto const & entry) {return(!entry.second->Entries().empty());}));
	for (auto const & [id, table] : data) {
		if (!table->Entries().empty()) {
			writer.Integer(id);
			writer.Value(ValueType(table));
		}
	}
}


std::map<int, TablePtr> Load_Data(ReaderClass & reader, int & count)
{
	std::map<int, TablePtr> data;
	std::int64_t const tables = reader.Integer(0, INT_MAX);
	for (std::int64_t index = 0; index < tables && reader.Is_Valid(); index++) {
		int const id = int(reader.Integer(INT_MIN, INT_MAX));
		ValueType const value = reader.Value();
		TablePtr const * const table = std::get_if<TablePtr>(&value);
		if (table == nullptr) {
			reader.Fail();
			break;
		}
		count += (*table)->Count();
		data[id] = *table;
	}
	return(data);
}


void Describe_Data(std::vector<std::string> & lines, std::string const & path, std::map<int, TablePtr> const & data)
{
	for (auto const & [id, table] : data) {
		if (!table->Entries().empty()) {
			Describe(lines, path + std::to_string(id), ValueType(table));
		}
	}
}

}


int Destroyed_ID(EventType const & event)
{
	if (event.Kind != EventKind::DESTROYED && event.Kind != EventKind::SOLD) {
		return(0);
	}
	for (auto const & [name, field] : event.Fields) {
		if (std::int64_t const * const id = std::get_if<std::int64_t>(&field); id != nullptr && name == "object_id") {
			return(int(*id));
		}
	}
	return(0);
}


char const * Event_Name(EventKind kind)
{
	return(EVENT_NAMES[std::size_t(kind)]);
}


bool Is_Decision(EventKind kind)
{
	switch (kind) {
		case EventKind::BEFORE_DAMAGE:
		case EventKind::BEFORE_BUILD:
		case EventKind::BEFORE_CAPTURE:
		case EventKind::BEFORE_SUPERWEAPON:
		case EventKind::BEFORE_CRATE:
			return(true);

		default:
			return(false);
	}
}


// What a protected call works on. Lua sees only a pointer to it.
struct RuntimeClass::ImplClass::JobType
{
	ImplClass * Impl = nullptr;
	SourceType const * Source = nullptr;
	int Index = 0;
	EventType const * Event = nullptr;
	ValueType const * Data = nullptr;
	std::string Error;
};


RuntimeClass::ImplClass::ImplClass(HostClass & host, LimitsType const & limits) :
	Host(host),
	Limits(limits)
{
}


RuntimeClass::ImplClass::~ImplClass(void)
{
	if (Lua != nullptr) {
		lua_close(Lua);
	}
}


RuntimeClass::ImplClass & RuntimeClass::ImplClass::From(lua_State * lua)
{
	return(**static_cast<ImplClass **>(lua_getextraspace(lua)));
}


void * RuntimeClass::ImplClass::Allocate(void * user, void * block, std::size_t oldsize, std::size_t newsize)
{
	ImplClass & impl = *static_cast<ImplClass *>(user);

	// For a new block Lua passes the kind of object instead of a size.
	std::size_t const held = block != nullptr ? oldsize : 0;

	if (newsize == 0) {
		std::free(block);
		impl.MemoryUsed -= held;
		return(nullptr);
	}
	if (newsize > held && impl.MemoryUsed + (newsize - held) > impl.Limits.Memory) {
		return(nullptr);
	}
	void * const result = std::realloc(block, newsize);
	if (result != nullptr) {
		impl.MemoryUsed += newsize;
		impl.MemoryUsed -= held;
	}
	return(result);
}


void RuntimeClass::ImplClass::Count_Hook(lua_State * lua, lua_Debug * activation)
{
	ImplClass & impl = From(lua);
	impl.Used += HOOK_INSTRUCTIONS;
	if (impl.Used > impl.UsedLimit) {
		lua_getinfo(lua, "Sl", activation);
		lua_pushfstring(lua, "%s:%d: the script ran too long", activation->short_src, activation->currentline);
		lua_error(lua);
	}
}


void RuntimeClass::ImplClass::Charge(lua_State * lua, std::int64_t instructions)
{
	Used += std::max<std::int64_t>(instructions, 0);
	if (Used > UsedLimit) {
		luaL_error(lua, "the script ran too long");
	}
}


void RuntimeClass::ImplClass::Begin_Change(lua_State * lua, std::string const & text)
{
	if (InlineDepth > 0) {
		luaL_error(lua, "a before_ handler can't change the game; use e:add, e:percent or e:cancel");
	}
	if (IsLoading) {
		luaL_error(lua, "the game can't be changed while scripts load; use on(\"match_start\", ...)");
	}
	Charge(lua, 50);

	lua_Debug activation;
	int line = 0;
	if (lua_getstack(lua, 1, &activation) != 0) {
		lua_getinfo(lua, "l", &activation);
		line = activation.currentline;
	}
	Add_Call(CurrentScript, line, text);
}


void RuntimeClass::ImplClass::Add_Call(int script, int line, std::string const & text)
{
	CallType call;
	call.Frame = Host.Frame();
	call.Script = script;
	call.Line = line;
	call.Text = text;

	HashClass hash(CallHash);
	hash.Add(std::int64_t(call.Frame));
	hash.Add(std::int64_t(call.Script));
	hash.Add(call.Text);
	CallHash = hash.Value();

	Calls.push_back(std::move(call));
	if (Calls.size() > RECENT_CALLS) {
		Calls.pop_front();
	}
}


/// <summary>
/// Ends script execution for the rest of the match. The first reason is kept.
/// </summary>
void RuntimeClass::ImplClass::Stop(std::string const & reason)
{
	if (StopReason.empty()) {
		StopReason = reason;
		Host.Log("Scripts stopped: " + reason);
	}
}


std::string RuntimeClass::ImplClass::Busiest_Script(void) const
{
	ScriptType const * busiest = nullptr;
	for (ScriptType const & script : Scripts) {
		if (busiest == nullptr || script.Instructions > busiest->Instructions) {
			busiest = &script;
		}
	}
	return(busiest != nullptr ? busiest->Name : std::string("none"));
}


/// <summary>
/// Runs the function with its own instruction count and catches every Lua error. Calls nest
/// when a script's change to the game makes the engine ask for a before_damage result.
/// </summary>
/// <returns>bool; Did the function finish without an error?</returns>
bool RuntimeClass::ImplClass::Run_Protected(lua_CFunction function, JobType & job, int script, std::int64_t limit)
{
	if (!StopReason.empty()) {
		job.Error = StopReason;
		return(false);
	}

	std::int64_t const outerused = std::exchange(Used, 0);
	std::int64_t const outerlimit = std::exchange(UsedLimit, limit);
	int const outerscript = std::exchange(CurrentScript, script);
	bool const isouter = outerscript < 0;

	job.Impl = this;
	int status = LUA_ERRRUN;
	if (lua_checkstack(Lua, 8) != 0) {
		int const level = lua_gettop(Lua);
		lua_sethook(Lua, Count_Hook, LUA_MASKCOUNT, HOOK_INSTRUCTIONS);
		lua_pushcfunction(Lua, function);
		lua_pushlightuserdata(Lua, &job);
		status = lua_pcall(Lua, 1, 0, 0);
		if (status != LUA_OK) {
			char const * const text = lua_type(Lua, -1) == LUA_TSTRING ? lua_tostring(Lua, -1) : nullptr;
			job.Error = text != nullptr ? text : "error without a message";
		}
		lua_settop(Lua, level);
	} else {
		job.Error = "too many nested calls";
	}

	Scripts[script].Instructions += Used;
	FrameUsed += Used;
	Used = outerused;
	UsedLimit = outerlimit;
	CurrentScript = outerscript;
	if (isouter) {
		lua_sethook(Lua, nullptr, 0, 0);
	} else {
		lua_sethook(Lua, Count_Hook, LUA_MASKCOUNT, HOOK_INSTRUCTIONS);
	}

	if (status == LUA_ERRMEM) {
		Stop("the scripts used too much memory while " + Scripts[script].Name + " was running");
	}
	return(status == LUA_OK);
}


int RuntimeClass::ImplClass::Load_Protected(lua_State * lua)
{
	JobType & job = *static_cast<JobType *>(lua_touserdata(lua, 1));
	std::string const chunk = "@" + job.Source->Name;
	if (luaL_loadbufferx(lua, job.Source->Text.data(), job.Source->Text.size(), chunk.c_str(), "t") != LUA_OK) {
		return(lua_error(lua));
	}
	Push_Globals(lua, job.Index);
	lua_setupvalue(lua, -2, 1);
	lua_call(lua, 0, 0);
	return(0);
}


bool RuntimeClass::ImplClass::Load(std::vector<SourceType> const & sources, std::string & error)
{
	if (Lua != nullptr) {
		error = "scripts are already loaded";
		return(false);
	}

	Lua = lua_newstate(Allocate, this, 0x4F54534Cu);
	if (Lua == nullptr) {
		error = "not enough memory to start Lua";
		return(false);
	}
	*static_cast<ImplClass **>(lua_getextraspace(Lua)) = this;
	lua_atpanic(Lua, Panic);

	lua_pushcfunction(Lua, [](lua_State * lua) {
		Open_Shared(lua);
		return(0);
	});
	if (lua_pcall(Lua, 0, 0, 0) != LUA_OK) {
		error = lua_tostring(Lua, -1);
		return(false);
	}

	// Handlers refer to scripts by index while they load, so every entry exists first.
	for (SourceType const & source : sources) {
		for (ScriptType const & script : Scripts) {
			if (script.Name == source.Name) {
				error = source.Name + " is listed twice";
				return(false);
			}
		}
		ScriptType script;
		script.Name = source.Name;
		script.State = std::make_shared<TableClass>();
		Scripts.push_back(std::move(script));
		Files.push_back({source.Name, SHA256Class::Digest(source.Text.data(), source.Text.size())});
	}

	IsLoading = true;
	for (int index = 0; index < int(sources.size()); index++) {
		JobType job;
		job.Source = &sources[index];
		job.Index = index;
		if (!Run_Protected(Load_Protected, job, index, Limits.LoadInstructions)) {
			error = job.Error;
			IsLoading = false;
			return(false);
		}
	}
	IsLoading = false;
	FrameUsed = 0;

	for (int index = 0; index < int(Handlers.size()); index++) {
		if (!Handlers[index].IsTimer) {
			Order[std::size_t(Handlers[index].Kind)].push_back(index);
		}
	}
	for (std::vector<int> & order : Order) {
		// Handlers are numbered in script order and then registration order, which the
		// stable sort keeps between equal priorities.
		std::stable_sort(order.begin(), order.end(), [this](int left, int right) {
			return(Handlers[left].Priority > Handlers[right].Priority);
		});
	}
	return(true);
}


int RuntimeClass::ImplClass::Handler_Protected(lua_State * lua)
{
	JobType & job = *static_cast<JobType *>(lua_touserdata(lua, 1));
	lua_rawgeti(lua, LUA_REGISTRYINDEX, job.Impl->Handlers[job.Index].Function);
	if (job.Event != nullptr) {
		Push_Event(lua, *job.Event);
	} else {
		Push_Copy(lua, *job.Data);
	}
	lua_call(lua, 1, 0);
	return(0);
}


bool RuntimeClass::ImplClass::Is_Runnable(int handler) const
{
	return(!Handlers[handler].IsOff && Handlers[handler].Failures < Limits.HandlerFailures);
}


bool RuntimeClass::ImplClass::Run_Handler(int handler, EventType const * event, ValueType const * data)
{
	JobType job;
	job.Index = handler;
	job.Event = event;
	job.Data = data;
	int const script = Handlers[handler].Script;
	if (Run_Protected(Handler_Protected, job, script, Limits.HandlerInstructions)) {
		return(true);
	}

	HandlerType & failed = Handlers[handler];
	failed.Failures++;
	std::string text = "Script error in " + failed.Name + ", frame " + std::to_string(Host.Frame()) + ": " + job.Error;
	if (failed.Failures == Limits.HandlerFailures) {
		text += " (switched off after " + std::to_string(failed.Failures) + " errors)";
	}
	Host.Log(text);
	return(false);
}


void RuntimeClass::ImplClass::Queue_Event(EventType event)
{
	if (!StopReason.empty() || Order[std::size_t(event.Kind)].empty()) {
		return;
	}
	if (Events.size() >= Limits.QueuedEvents) {
		Stop("more than " + std::to_string(Limits.QueuedEvents) + " events are waiting; the busiest script is " + Busiest_Script());
		return;
	}
	Events.push_back(std::move(event));
}


void RuntimeClass::ImplClass::Remove_Data(TablePtr const & table)
{
	StateCount -= table->Count();
	table->Mark_Removed();
}


/// <summary>
/// Removes the data of every object that is gone. An object with a destroyed or sold event that
/// still waits keeps its data until the handlers have seen it.
/// </summary>
void RuntimeClass::ImplClass::Remove_Dead_Data(void)
{
	std::set<std::int64_t> waiting;
	for (EventType const & event : Events) {
		waiting.insert(Destroyed_ID(event));
	}
	for (ScriptType & script : Scripts) {
		std::erase_if(script.ObjectData, [&](auto const & entry) {
			if (Host.Is_Object(entry.first) || waiting.contains(entry.first)) {
				return(false);
			}
			Remove_Data(entry.second);
			return(true);
		});
	}
}


void RuntimeClass::ImplClass::Move_Object_Data(int from, int to)
{
	for (ScriptType & script : Scripts) {
		auto const old = script.ObjectData.find(from);
		if (old == script.ObjectData.end() || from == to) {
			continue;
		}
		TablePtr const table = old->second;
		script.ObjectData.erase(old);
		TablePtr & place = script.ObjectData[to];
		if (place != nullptr) {
			Remove_Data(place);
		}
		place = table;
	}
}


/// <summary>
/// Looks for units that crossed an area's edge and for changes in power, and then runs the
/// timers that are due and the queued events, in order. Events that the
/// scripts cause wait for the next frame. When the frame's instruction limit is reached, the
/// rest waits too, but at least one handler runs every frame so that the queue always moves.
/// </summary>
void RuntimeClass::ImplClass::Run_Frame(void)
{
	bool hasrun = false;
	auto const is_full = [&](void) {
		return(!StopReason.empty() || (hasrun && FrameUsed >= Limits.FrameInstructions));
	};

	for (auto & [number, button] : Buttons) {
		button.IsPressed = false;
	}
	if (StopReason.empty()) {
		Update_Power();
		Update_Areas();
	}

	std::int64_t const frame = Host.Frame();
	while (!Timers.empty() && Timers.begin()->first.first <= frame && !is_full()) {
		TimerType const timer = std::move(Timers.begin()->second);
		Timers.erase(Timers.begin());
		if (Is_Runnable(timer.Handler)) {
			Run_Handler(timer.Handler, nullptr, &timer.Data);
			hasrun = true;
		}
	}

	std::size_t const batch = Events.size();
	for (std::size_t count = 0; count < batch && !is_full(); count++) {
		EventType const event = Events.front();
		std::vector<int> const & order = Order[std::size_t(event.Kind)];
		int next = event.NextHandler;
		while (next < int(order.size()) && !is_full()) {
			int const handler = order[next++];
			if (Is_Runnable(handler) && (event.Script < 0 || event.Script == Handlers[handler].Script)) {
				Run_Handler(handler, &event, nullptr);
				hasrun = true;
			}
		}
		if (next < int(order.size())) {
			Events.front().NextHandler = next;
			break;
		}
		Events.pop_front();
	}

	if (StopReason.empty()) {
		Update_Prompts();
	}
	Remove_Dead_Data();
	LastFrameUsed = std::exchange(FrameUsed, 0);
}


/// <summary>
/// Asks the handlers of a before_ event for changes and applies them together, so that the
/// result does not depend on the order of the scripts. A handler that fails changes nothing.
/// </summary>
/// <param name="amount">The number that the event is about, before any change.</param>
DecisionType RuntimeClass::ImplClass::Decide(EventType const & event, int amount)
{
	DecisionType decision;
	decision.Amount = amount;
	std::vector<int> const & order = Order[std::size_t(event.Kind)];
	if (order.empty() || !StopReason.empty() || InlineDepth >= MAX_INLINE_DEPTH) {
		return(decision);
	}

	constexpr std::int64_t LIMIT = 1000000000;
	ModifiersType total;
	InlineDepth++;
	for (int const handler : order) {
		if (FrameUsed >= Limits.FrameInstructions) {
			break;
		}
		if (!Is_Runnable(handler)) {
			continue;
		}
		ModifiersType changes;
		changes.HasAmount = event.Kind == EventKind::BEFORE_DAMAGE || event.Kind == EventKind::BEFORE_BUILD;
		changes.HasChoice = event.Kind == EventKind::BEFORE_CRATE;
		ModifiersType * const outer = std::exchange(Modifiers, &changes);
		bool const finished = Run_Handler(handler, &event, nullptr);
		Modifiers = outer;
		if (finished) {
			total.Add = total.Add + changes.Add;
			total.Percent = total.Percent + changes.Percent;
			total.IsCanceled = total.IsCanceled || changes.IsCanceled;
			if (total.Reason.empty()) {
				total.Reason = changes.Reason;
			}
			if (total.Choice.empty()) {
				total.Choice = changes.Choice;
			}
		}
	}
	InlineDepth--;

	decision.IsCanceled = total.IsCanceled;
	decision.Reason = std::move(total.Reason);
	decision.Choice = std::move(total.Choice);
	std::int64_t const base = std::clamp<std::int64_t>(amount + total.Add, 0, LIMIT);
	std::int64_t const percent = std::clamp<std::int64_t>(100 + total.Percent, 0, LIMIT);
	decision.Amount = int(std::min<std::int64_t>(base * percent / 100, INT_MAX));
	return(decision);
}


/// <summary>
/// Returns what the scripts add to the frame's checksum. Every frame covers the calls that
/// changed the game; every 64th frame also covers the saved data, the timers and the queue.
/// </summary>
std::uint32_t RuntimeClass::ImplClass::Checksum(int frame) const
{
	HashClass hash(CallHash);

	// A machine whose scripts stopped alone is out of sync from this frame on.
	hash.Add(std::int64_t(StopReason.empty() ? 0 : 1));
	if (frame % STATE_CHECK_FRAMES == 0) {
		std::vector<std::uint8_t> bytes;
		Save(bytes);
		hash.Add(bytes.data(), bytes.size());
	}
	return(hash.Folded());
}


void RuntimeClass::ImplClass::Save(std::vector<std::uint8_t> & bytes) const
{
	WriterClass writer;
	writer.Raw(SAVE_MAGIC, sizeof(SAVE_MAGIC));
	writer.Integer(SAVE_VERSION);

	writer.Integer(std::int64_t(Files.size()));
	for (FileType const & file : Files) {
		writer.Text(file.Name);
		writer.Raw(file.Digest.data(), file.Digest.size());
	}
	for (ScriptType const & script : Scripts) {
		writer.Value(ValueType(script.State));
		Save_Data(writer, script.ObjectData);
		Save_Data(writer, script.HouseData);
		writer.Integer(script.Instructions);
	}

	writer.Integer(std::int64_t(Handlers.size()));
	for (HandlerType const & handler : Handlers) {
		writer.Byte(handler.IsOff ? 1 : 0);
		writer.Integer(handler.Failures);
	}

	writer.Integer(NextTimer);
	writer.Integer(std::int64_t(Timers.size()));
	for (auto const & [key, timer] : Timers) {
		writer.Integer(key.first);
		writer.Integer(key.second);
		writer.Integer(timer.Handler);
		writer.Value(timer.Data);
	}

	writer.Integer(std::int64_t(Events.size()));
	for (EventType const & event : Events) {
		writer.Byte(std::uint8_t(event.Kind));
		writer.Integer(event.NextHandler);
		writer.Integer(event.Script);
		writer.Integer(std::int64_t(event.Fields.size()));
		for (auto const & [name, field] : event.Fields) {
			writer.Text(name);
			Save_Field(writer, field);
		}
	}

	Save_Prompts(writer);
	Save_Watches(writer);
	writer.Integer(std::int64_t(CallHash));
	writer.Text(StopReason);
	bytes = std::move(writer.Bytes);
}


/// <summary>
/// Puts back what Save wrote and queues match_loaded. The same scripts must have been loaded
/// first. A save that does not fit them changes nothing.
/// </summary>
bool RuntimeClass::ImplClass::Restore(std::span<std::uint8_t const> bytes, std::string & error)
{
	ReaderClass reader(bytes);
	char magic[sizeof(SAVE_MAGIC)] = {};
	reader.Raw(magic, sizeof(magic));
	if (!std::equal(std::begin(magic), std::end(magic), std::begin(SAVE_MAGIC)) || reader.Integer() != SAVE_VERSION) {
		error = "the save has no script data that this build can read";
		return(false);
	}

	if (reader.Integer() != std::int64_t(Files.size())) {
		error = "the save was made with a different list of scripts";
		return(false);
	}
	for (FileType const & file : Files) {
		std::string const name = reader.Text();
		SHA256Class::DigestType digest = {};
		reader.Raw(digest.data(), digest.size());
		if (name != file.Name || digest != file.Digest) {
			error = "the save was made with a different version of " + file.Name;
			return(false);
		}
	}

	std::vector<TablePtr> states;
	std::vector<DataType> objects;
	std::vector<DataType> houses;
	std::vector<std::int64_t> instructions;
	int count = 0;
	for (std::size_t index = 0; index < Scripts.size(); index++) {
		ValueType const value = reader.Value();
		TablePtr const * const table = std::get_if<TablePtr>(&value);
		if (table == nullptr) {
			reader.Fail();
			break;
		}
		count += (*table)->Count();
		states.push_back(*table);
		objects.push_back(Load_Data(reader, count));
		houses.push_back(Load_Data(reader, count));
		instructions.push_back(reader.Integer());
	}

	std::vector<HandlerType> handlers = Handlers;
	if (reader.Integer() != std::int64_t(handlers.size())) {
		reader.Fail();
	}
	for (HandlerType & handler : handlers) {
		handler.IsOff = reader.Byte() != 0;
		handler.Failures = int(reader.Integer(0, INT_MAX));
	}

	std::int64_t const nexttimer = reader.Integer(1, INT64_MAX);
	std::map<TimerKey, TimerType> timers;
	std::int64_t const timercount = reader.Integer(0, Limits.Timers);
	for (std::int64_t index = 0; index < timercount && reader.Is_Valid(); index++) {
		std::int64_t const due = reader.Integer();
		std::int64_t const id = reader.Integer();
		TimerType timer;
		timer.Handler = int(reader.Integer(0, INT_MAX));
		timer.Data = reader.Value();
		if (timer.Handler >= int(handlers.size()) || !handlers[timer.Handler].IsTimer) {
			reader.Fail();
		}
		timers.emplace(TimerKey(due, id), std::move(timer));
	}

	std::deque<EventType> events;
	std::int64_t const eventcount = reader.Integer(0, std::int64_t(Limits.QueuedEvents));
	for (std::int64_t index = 0; index < eventcount && reader.Is_Valid(); index++) {
		EventType event;
		std::uint8_t const kind = reader.Byte();
		if (kind >= std::uint8_t(EventKind::COUNT)) {
			reader.Fail();
			break;
		}
		event.Kind = EventKind(kind);
		event.NextHandler = int(reader.Integer(0, INT_MAX));
		event.Script = int(reader.Integer(-1, std::int64_t(Scripts.size()) - 1));
		std::int64_t const fields = reader.Integer(0, 64);
		for (std::int64_t field = 0; field < fields && reader.Is_Valid(); field++) {
			std::string name = reader.Text();
			event.Fields.emplace_back(std::move(name), Load_Field(reader));
		}
		events.push_back(std::move(event));
	}

	PromptsType prompts;
	Load_Prompts(reader, prompts);
	WatchesType watches;
	Load_Watches(reader, watches);

	std::uint64_t const callhash = std::uint64_t(reader.Integer());
	std::string stopreason = reader.Text();
	if (!reader.Is_Valid() || !reader.Is_At_End()) {
		error = "the script data in the save is damaged";
		return(false);
	}

	for (std::size_t index = 0; index < Scripts.size(); index++) {
		Scripts[index].State->Swap(*states[index]);
		states[index]->Mark_Removed();
		for (auto const & [id, table] : Scripts[index].ObjectData) {
			table->Mark_Removed();
		}
		for (auto const & [id, table] : Scripts[index].HouseData) {
			table->Mark_Removed();
		}
		Scripts[index].ObjectData = std::move(objects[index]);
		Scripts[index].HouseData = std::move(houses[index]);
		Scripts[index].Instructions = instructions[index];
	}
	StateCount = count;
	Handlers = std::move(handlers);
	NextTimer = nexttimer;
	Timers = std::move(timers);
	Events = std::move(events);
	Questions = std::move(prompts.Questions);
	Buttons = std::move(prompts.Buttons);
	NextPrompt = prompts.Next;
	Areas = std::move(watches.Areas);
	LowPower = std::move(watches.LowPower);
	CallHash = callhash;
	StopReason = std::move(stopreason);
	Calls.clear();

	EventType loaded;
	loaded.Kind = EventKind::MATCH_LOADED;
	Queue_Event(std::move(loaded));
	return(true);
}


RuntimeClass::RuntimeClass(HostClass & host, LimitsType const & limits) :
	Impl(std::make_unique<ImplClass>(host, limits))
{
}


RuntimeClass::~RuntimeClass(void) = default;


/// <summary>
/// Runs every script file once, which registers its handlers.
/// </summary>
/// <param name="error">Receives what went wrong, with the file and line when there is one.</param>
bool RuntimeClass::Load(std::vector<SourceType> const & sources, std::string & error)
{
	return(Impl->Load(sources, error));
}


bool RuntimeClass::Has_Handlers(EventKind kind) const
{
	return(!Impl->Order[std::size_t(kind)].empty());
}


void RuntimeClass::Queue(EventType event)
{
	Impl->Queue_Event(std::move(event));
}


void RuntimeClass::Move_Object_Data(int from, int to)
{
	Impl->Move_Object_Data(from, to);
}


/// <summary>
/// Asks the before_damage handlers for changes.
/// </summary>
/// <returns>int; the damage to apply, which is never negative</returns>
int RuntimeClass::Before_Damage(int target, int source, int amount, std::string const & warhead)
{
	if (amount <= 0 || !Has_Handlers(EventKind::BEFORE_DAMAGE)) {
		return(amount);
	}
	EventType event;
	event.Kind = EventKind::BEFORE_DAMAGE;
	event.Fields.emplace_back("target", ObjectType{target});
	if (source != 0) {
		event.Fields.emplace_back("source", ObjectType{source});
	}
	event.Fields.emplace_back("amount", std::int64_t(amount));
	event.Fields.emplace_back("warhead", warhead);
	DecisionType const decision = Impl->Decide(event, amount);
	return(decision.IsCanceled ? 0 : decision.Amount);
}


/// <summary>
/// Asks the before_build handlers if the house may build the type, and for what price.
/// </summary>
DecisionType RuntimeClass::Before_Build(int house, std::string const & type, int price)
{
	EventType event;
	event.Kind = EventKind::BEFORE_BUILD;
	event.Fields.emplace_back("house", HouseType{house});
	event.Fields.emplace_back("type", type);
	event.Fields.emplace_back("price", std::int64_t(price));
	return(Impl->Decide(event, price));
}


/// <summary>
/// Asks the handlers of a before_ event that has no number to change.
/// </summary>
DecisionType RuntimeClass::Decide(EventType const & event)
{
	return(Impl->Decide(event, 0));
}


void RuntimeClass::Run_Frame(void)
{
	Impl->Run_Frame();
}


bool RuntimeClass::Press(int house, int number, int answer)
{
	return(Impl->Press(house, number, answer));
}


/// <summary>
/// Returns what the house's own player may click. It is empty after the scripts have stopped.
/// </summary>
PanelType RuntimeClass::Panel(int house) const
{
	return(Impl->Panel(house));
}


std::string const & RuntimeClass::Stop_Reason(void) const
{
	return(Impl->StopReason);
}


std::uint32_t RuntimeClass::Checksum(int frame) const
{
	return(Impl->Checksum(frame));
}


void RuntimeClass::Save(std::vector<std::uint8_t> & bytes) const
{
	Impl->Save(bytes);
}


bool RuntimeClass::Restore(std::span<std::uint8_t const> bytes, std::string & error)
{
	return(Impl->Restore(bytes, error));
}


std::vector<RuntimeClass::FileType> const & RuntimeClass::Files(void) const
{
	return(Impl->Files);
}


std::vector<std::string> RuntimeClass::Recent_Calls(void) const
{
	std::vector<std::string> lines;
	for (ImplClass::CallType const & call : Impl->Calls) {
		lines.push_back("frame " + std::to_string(call.Frame) + "  " + Impl->Scripts[call.Script].Name + ":"
			+ std::to_string(call.Line) + "  " + call.Text);
	}
	return(lines);
}


std::vector<std::string> RuntimeClass::Describe_State(void) const
{
	std::vector<std::string> lines;
	for (ImplClass::ScriptType const & script : Impl->Scripts) {
		Describe(lines, script.Name + " state", ValueType(script.State));
		Describe_Data(lines, script.Name + " object ", script.ObjectData);
		Describe_Data(lines, script.Name + " house ", script.HouseData);
	}
	Impl->Describe_Prompts(lines);
	Impl->Describe_Watches(lines);
	return(lines);
}


int RuntimeClass::Last_Frame_Instructions(void) const
{
	return(int(std::min<std::int64_t>(Impl->LastFrameUsed, INT_MAX)));
}

}
