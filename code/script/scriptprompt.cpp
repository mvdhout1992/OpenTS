/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


// Questions that a player answers and buttons that a player presses.
//
// Every machine keeps every player's questions and buttons. Only the player's own machine draws
// them, and a click comes back through Press on every machine in the same frame.

#include "script/scriptbind.h"
#include "script/scriptimpl.h"

#include <algorithm>
#include <climits>
#include <iterator>
#include <set>

namespace Script
{

namespace {

constexpr int MAX_QUESTIONS = 9;
constexpr int MAX_BUTTONS = 8;
constexpr int MIN_ANSWERS = 2;
constexpr int MAX_ANSWERS = 8;
constexpr int MAX_TEXT = 500;
constexpr int MAX_LABEL = 64;
constexpr int MAX_FRAMES = 10000000;
constexpr std::int64_t NO_LIMIT = INT64_MAX;


ImplType & Check_Impl(lua_State * lua)
{
	ImplType & impl = ImplType::From(lua);
	impl.Charge(lua, 20);
	return(impl);
}


std::string Check_Text(lua_State * lua, int index, char const * name, int limit)
{
	if (lua_type(lua, index) != LUA_TSTRING) {
		luaL_error(lua, "%s must be text", name);
	}
	std::size_t size = 0;
	char const * const text = lua_tolstring(lua, index, &size);
	if (size == 0 || size > std::size_t(limit)) {
		luaL_error(lua, "%s must be 1 to %d bytes long", name, limit);
	}
	return(std::string(text, size));
}


void Check_Table(lua_State * lua, int index, char const * example)
{
	if (!lua_istable(lua, index) && Test_State(lua, index) == nullptr) {
		luaL_error(lua, "expected a table, such as %s", example);
	}
}


// Leaves the text as it is and returns false when the table has no such field.
bool Read_Text(lua_State * lua, int index, char const * name, int limit, std::string & text)
{
	bool const isfound = lua_getfield(lua, index, name) != LUA_TNIL;
	if (isfound) {
		text = Check_Text(lua, -1, name, limit);
	}
	lua_pop(lua, 1);
	return(isfound);
}


// Reading a table can run script code, so an option's table is read before anything changes.
void Read_Answers(lua_State * lua, ImplType::QuestionType & question)
{
	lua_getfield(lua, 3, "answers");
	int const list = lua_gettop(lua);
	Check_Table(lua, list, "answers = { { id = \"yes\", text = \"Yes\" }, { id = \"no\", text = \"No\" } }");
	for (int entry = 1; lua_geti(lua, list, entry) != LUA_TNIL; entry++) {
		if (entry > MAX_ANSWERS) {
			luaL_error(lua, "a question can have at most %d answers", MAX_ANSWERS);
		}
		int const table = lua_gettop(lua);
		Check_Table(lua, table, "{ id = \"yes\", text = \"Yes\" }");
		ImplType::AnswerType answer;
		if (!Read_Text(lua, table, "id", MAX_LABEL, answer.ID) || !Read_Text(lua, table, "text", MAX_LABEL, answer.Text)) {
			luaL_error(lua, "answer %d needs an id and a text", entry);
		}
		for (ImplType::AnswerType const & other : question.Answers) {
			if (other.ID == answer.ID) {
				luaL_error(lua, "two answers have the id '%s'", answer.ID.c_str());
			}
		}
		question.Answers.push_back(std::move(answer));
		lua_pop(lua, 1);
	}
	lua_pop(lua, 2);
	if (int(question.Answers.size()) < MIN_ANSWERS) {
		luaL_error(lua, "a question needs at least %d answers", MIN_ANSWERS);
	}

	std::string choice;
	if (Read_Text(lua, 3, "default", MAX_LABEL, choice)) {
		auto const found = std::find_if(question.Answers.begin(), question.Answers.end(), [&](ImplType::AnswerType const & answer) {
			return(answer.ID == choice);
		});
		if (found == question.Answers.end()) {
			luaL_error(lua, "the default '%s' is not one of the answers", choice.c_str());
		}
		question.Default = int(found - question.Answers.begin());
	}
}


template<class T>
auto Find_Prompt(std::map<int, T> & prompts, int script, int house, std::string const & id)
{
	return(std::find_if(prompts.begin(), prompts.end(), [&](auto const & entry) {
		return(entry.second.Script == script && entry.second.House == house && entry.second.ID == id);
	}));
}


template<class T>
int Count_Prompts(std::map<int, T> const & prompts, int house)
{
	return(int(std::count_if(prompts.begin(), prompts.end(), [&](auto const & entry) {return(entry.second.House == house);})));
}


// An observer and a house that only fills the map have no player who could answer.
bool Can_Prompt(ImplType const & impl, int house)
{
	std::vector<int> const houses = impl.Host.Houses();
	return(std::find(houses.begin(), houses.end(), house) != houses.end() && !impl.Host.Is_House_Defeated(house));
}


int Push_Bool(lua_State * lua, bool value)
{
	lua_pushboolean(lua, value);
	return(1);
}


int House_Ask(lua_State * lua)
{
	ImplType & impl = Check_Impl(lua);
	ImplType::QuestionType question;
	question.Script = impl.CurrentScript;
	question.House = Handle_ID(lua, 1, HOUSE_TYPE);
	question.ID = Check_Text(lua, 2, "the question's name", MAX_LABEL);
	Check_Table(lua, 3, "{ text = \"Attack now?\", answers = { ... } }");
	if (!Read_Text(lua, 3, "text", MAX_TEXT, question.Text)) {
		return(luaL_error(lua, "a question needs a text"));
	}
	Read_Answers(lua, question);
	if (lua_getfield(lua, 3, "frames") != LUA_TNIL) {
		int isnumber = 0;
		lua_Integer const frames = lua_tointegerx(lua, -1, &isnumber);
		if (isnumber == 0 || frames < 1 || frames > MAX_FRAMES) {
			return(luaL_error(lua, "frames must be a whole number from 1 to %d", MAX_FRAMES));
		}
		question.Frames = int(frames);
	}

	impl.Begin_Change(lua, "ask " + std::to_string(question.House) + " " + question.ID);
	if (!Can_Prompt(impl, question.House) || Count_Prompts(impl.Questions, question.House) >= MAX_QUESTIONS
			|| Find_Prompt(impl.Questions, question.Script, question.House, question.ID) != impl.Questions.end()) {
		return(Push_Bool(lua, false));
	}
	impl.Questions.emplace(impl.NextPrompt++, std::move(question));
	return(Push_Bool(lua, true));
}


int House_Cancel_Question(lua_State * lua)
{
	ImplType & impl = Check_Impl(lua);
	int const house = Handle_ID(lua, 1, HOUSE_TYPE);
	std::string const id = Check_Text(lua, 2, "the question's name", MAX_LABEL);
	impl.Begin_Change(lua, "cancel_question " + std::to_string(house) + " " + id);
	auto const question = Find_Prompt(impl.Questions, impl.CurrentScript, house, id);
	bool const isfound = question != impl.Questions.end();
	if (isfound) {
		impl.Questions.erase(question);
	}
	return(Push_Bool(lua, isfound));
}


// What a script gave for a button. A field that it left out keeps its value.
struct ButtonOptionsType
{
	std::string Text;
	std::string Tip;
	bool HasText = false;
	bool HasTip = false;
	bool HasEnabled = false;
	bool IsEnabled = true;
	bool HasTargetOption = false;
	bool HasTarget = false;
};


ButtonOptionsType Read_Button(lua_State * lua)
{
	Check_Table(lua, 3, "{ text = \"Call squad\" }");
	ButtonOptionsType options;
	options.HasText = Read_Text(lua, 3, "text", MAX_LABEL, options.Text);
	options.HasTip = Read_Text(lua, 3, "tip", MAX_TEXT, options.Tip);
	if (lua_getfield(lua, 3, "enabled") != LUA_TNIL) {
		if (!lua_isboolean(lua, -1)) {
			luaL_error(lua, "enabled must be true or false");
		}
		options.HasEnabled = true;
		options.IsEnabled = lua_toboolean(lua, -1) != 0;
	}
	if (lua_getfield(lua, 3, "target") != LUA_TNIL) {
		bool const isoff = lua_isboolean(lua, -1) && lua_toboolean(lua, -1) == 0;
		if (!isoff && (lua_type(lua, -1) != LUA_TSTRING || std::string(lua_tostring(lua, -1)) != "cell")) {
			luaL_error(lua, "target must be \"cell\" or false");
		}
		options.HasTargetOption = true;
		options.HasTarget = !isoff;
	}
	lua_pop(lua, 2);
	return(options);
}


void Apply_Button(ImplType::ButtonType & button, ButtonOptionsType const & options)
{
	if (options.HasText) {
		button.Text = options.Text;
	}
	if (options.HasTip) {
		button.Tip = options.Tip;
	}
	if (options.HasEnabled) {
		button.IsEnabled = options.IsEnabled;
	}
	if (options.HasTargetOption) {
		button.HasTarget = options.HasTarget;
	}
}


int House_Add_Button(lua_State * lua)
{
	ImplType & impl = Check_Impl(lua);
	int const house = Handle_ID(lua, 1, HOUSE_TYPE);
	std::string const id = Check_Text(lua, 2, "the button's name", MAX_LABEL);
	ButtonOptionsType const options = Read_Button(lua);
	if (!options.HasText) {
		return(luaL_error(lua, "a button needs a text"));
	}
	impl.Begin_Change(lua, "add_button " + std::to_string(house) + " " + id);
	auto button = Find_Prompt(impl.Buttons, impl.CurrentScript, house, id);
	if (button == impl.Buttons.end()) {
		if (!Can_Prompt(impl, house) || Count_Prompts(impl.Buttons, house) >= MAX_BUTTONS) {
			return(Push_Bool(lua, false));
		}
		button = impl.Buttons.emplace(impl.NextPrompt++, ImplType::ButtonType()).first;
		button->second.Script = impl.CurrentScript;
		button->second.House = house;
		button->second.ID = id;
	}
	Apply_Button(button->second, options);
	return(Push_Bool(lua, true));
}


int House_Set_Button(lua_State * lua)
{
	ImplType & impl = Check_Impl(lua);
	int const house = Handle_ID(lua, 1, HOUSE_TYPE);
	std::string const id = Check_Text(lua, 2, "the button's name", MAX_LABEL);
	ButtonOptionsType const options = Read_Button(lua);
	impl.Begin_Change(lua, "set_button " + std::to_string(house) + " " + id);
	auto const button = Find_Prompt(impl.Buttons, impl.CurrentScript, house, id);
	if (button == impl.Buttons.end()) {
		return(Push_Bool(lua, false));
	}
	Apply_Button(button->second, options);
	return(Push_Bool(lua, true));
}


int House_Remove_Button(lua_State * lua)
{
	ImplType & impl = Check_Impl(lua);
	int const house = Handle_ID(lua, 1, HOUSE_TYPE);
	std::string const id = Check_Text(lua, 2, "the button's name", MAX_LABEL);
	impl.Begin_Change(lua, "remove_button " + std::to_string(house) + " " + id);
	auto const button = Find_Prompt(impl.Buttons, impl.CurrentScript, house, id);
	bool const isfound = button != impl.Buttons.end();
	if (isfound) {
		impl.Buttons.erase(button);
	}
	return(Push_Bool(lua, isfound));
}


constexpr luaL_Reg HOUSE_METHODS[] = {
	{"add_button", House_Add_Button},
	{"ask", House_Ask},
	{"cancel_question", House_Cancel_Question},
	{"remove_button", House_Remove_Button},
	{"set_button", House_Set_Button},
	{nullptr, nullptr},
};


std::string Load_Text(ReaderClass & reader, int limit)
{
	std::string text = reader.Text();
	if (text.size() > std::size_t(limit)) {
		reader.Fail();
	}
	return(text);
}

}


int Pack_Cell(CellType cell)
{
	return((cell.Y << 16) | (cell.X & 0xFFFF));
}


void Add_Prompts(lua_State * lua)
{
	Add_Methods(lua, HOUSE_TYPE, HOUSE_METHODS);
}


/// <summary>
/// Closes the question and sends its answer to the script that asked.
/// </summary>
/// <param name="by">Who decided: "player", "computer", "timeout" or "defeat".</param>
void RuntimeClass::ImplClass::Answer(int number, int answer, char const * by)
{
	QuestionType const question = std::move(Questions.at(number));
	Questions.erase(number);
	std::string const & choice = question.Answers[std::size_t(answer)].ID;
	Add_Call(question.Script, 0, "answer " + std::to_string(question.House) + " " + question.ID + " " + choice + " by " + by);

	EventType event;
	event.Kind = EventKind::ANSWER;
	event.Script = question.Script;
	event.Fields.emplace_back("house", HouseType{question.House});
	event.Fields.emplace_back("question", question.ID);
	event.Fields.emplace_back("answer", choice);
	event.Fields.emplace_back("by", std::string(by));
	Queue_Event(std::move(event));
}


/// <summary>
/// Opens each house's next question and closes the open one when its time is over, or at once
/// for a house that no player controls.
/// </summary>
void RuntimeClass::ImplClass::Update_Prompts(void)
{
	std::set<int> houses;
	std::vector<int> open;
	for (auto const & [number, question] : Questions) {
		if (houses.insert(question.House).second) {
			open.push_back(number);
		}
	}

	std::int64_t const frame = Host.Frame();
	for (int const number : open) {
		QuestionType & question = Questions.at(number);
		if (Host.Is_House_Defeated(question.House)) {
			Answer(number, question.Default, "defeat");
		} else if (!Host.Is_House_Human(question.House)) {
			Answer(number, Host.Random(0, int(question.Answers.size()) - 1), "computer");
		} else if (question.Due == 0) {
			question.Due = question.Frames > 0 ? frame + question.Frames : NO_LIMIT;
		} else if (frame >= question.Due) {
			Answer(number, question.Default, "timeout");
		}
	}
	std::erase_if(Buttons, [&](auto const & entry) {return(Host.Is_House_Defeated(entry.second.House));});
}


/// <summary>
/// Handles a click that arrived from a player's machine, which may be late or forged.
/// </summary>
/// <param name="answer">The chosen answer of a question, the packed cell for a button with a
/// target, and ignored for another button.</param>
/// <returns>bool; Did the click still count?</returns>
bool RuntimeClass::ImplClass::Press(int house, int number, int answer)
{
	if (!StopReason.empty()) {
		return(false);
	}

	auto const question = Questions.find(number);
	if (question != Questions.end()) {
		if (question->second.House != house || question->second.Due == 0 || answer < 0 || answer >= int(question->second.Answers.size())) {
			return(false);
		}
		Answer(number, answer, "player");
		return(true);
	}

	auto const entry = Buttons.find(number);
	if (entry == Buttons.end() || entry->second.House != house || !entry->second.IsEnabled || entry->second.IsPressed) {
		return(false);
	}
	ButtonType & button = entry->second;
	if (button.HasTarget && answer < 0) {
		return(false);
	}
	CellType const cell = {answer & 0xFFFF, answer >> 16};
	button.IsPressed = true;
	Add_Call(button.Script, 0, "button " + std::to_string(house) + " " + button.ID + (button.HasTarget ? " " + Cell_Text(cell) : ""));

	EventType event;
	event.Kind = EventKind::BUTTON;
	event.Script = button.Script;
	event.Fields.emplace_back("house", HouseType{house});
	event.Fields.emplace_back("button", button.ID);
	if (button.HasTarget) {
		event.Fields.emplace_back("cell", cell);
	}
	Queue_Event(std::move(event));
	return(true);
}


PanelType RuntimeClass::ImplClass::Panel(int house) const
{
	PanelType panel;
	if (!StopReason.empty()) {
		return(panel);
	}
	for (auto const & [number, question] : Questions) {
		if (question.House == house) {
			if (question.Due != 0) {
				panel.Question = number;
				panel.Text = question.Text;
				for (AnswerType const & answer : question.Answers) {
					panel.Answers.push_back(answer.Text);
				}
				if (question.Due != NO_LIMIT) {
					panel.Frames = question.Frames;
					panel.FramesLeft = int(std::clamp<std::int64_t>(question.Due - Host.Frame(), 0, question.Frames));
				}
			}
			break;
		}
	}
	for (auto const & [number, button] : Buttons) {
		if (button.House == house) {
			panel.Buttons.push_back({number, button.Text, button.Tip, button.IsEnabled, button.HasTarget});
		}
	}
	return(panel);
}


void RuntimeClass::ImplClass::Save_Prompts(WriterClass & writer) const
{
	writer.Integer(NextPrompt);
	writer.Integer(std::int64_t(Questions.size()));
	for (auto const & [number, question] : Questions) {
		writer.Integer(number);
		writer.Integer(question.Script);
		writer.Integer(question.House);
		writer.Text(question.ID);
		writer.Text(question.Text);
		writer.Integer(question.Default);
		writer.Integer(question.Frames);
		writer.Integer(question.Due);
		writer.Integer(std::int64_t(question.Answers.size()));
		for (AnswerType const & answer : question.Answers) {
			writer.Text(answer.ID);
			writer.Text(answer.Text);
		}
	}
	writer.Integer(std::int64_t(Buttons.size()));
	for (auto const & [number, button] : Buttons) {
		writer.Integer(number);
		writer.Integer(button.Script);
		writer.Integer(button.House);
		writer.Text(button.ID);
		writer.Text(button.Text);
		writer.Text(button.Tip);
		writer.Byte(button.IsEnabled ? 1 : 0);
		writer.Byte(button.IsPressed ? 1 : 0);
		writer.Byte(button.HasTarget ? 1 : 0);
	}
}


void RuntimeClass::ImplClass::Load_Prompts(ReaderClass & reader, PromptsType & prompts) const
{
	std::int64_t const lastscript = std::int64_t(Scripts.size()) - 1;
	prompts.Next = int(reader.Integer(1, INT_MAX));
	std::int64_t const questions = reader.Integer(0, INT_MAX);
	for (std::int64_t index = 0; index < questions && reader.Is_Valid(); index++) {
		int const number = int(reader.Integer(1, INT_MAX));
		QuestionType question;
		question.Script = int(reader.Integer(0, lastscript));
		question.House = int(reader.Integer(INT_MIN, INT_MAX));
		question.ID = Load_Text(reader, MAX_LABEL);
		question.Text = Load_Text(reader, MAX_TEXT);
		question.Default = int(reader.Integer(0, MAX_ANSWERS - 1));
		question.Frames = int(reader.Integer(0, MAX_FRAMES));
		question.Due = reader.Integer(0, NO_LIMIT);
		std::int64_t const answers = reader.Integer(MIN_ANSWERS, MAX_ANSWERS);
		for (std::int64_t entry = 0; entry < answers && reader.Is_Valid(); entry++) {
			AnswerType answer;
			answer.ID = Load_Text(reader, MAX_LABEL);
			answer.Text = Load_Text(reader, MAX_LABEL);
			question.Answers.push_back(std::move(answer));
		}
		if (question.Default >= int(question.Answers.size())) {
			reader.Fail();
		}
		prompts.Questions.emplace(number, std::move(question));
	}
	std::int64_t const buttons = reader.Integer(0, INT_MAX);
	for (std::int64_t index = 0; index < buttons && reader.Is_Valid(); index++) {
		int const number = int(reader.Integer(1, INT_MAX));
		ButtonType button;
		button.Script = int(reader.Integer(0, lastscript));
		button.House = int(reader.Integer(INT_MIN, INT_MAX));
		button.ID = Load_Text(reader, MAX_LABEL);
		button.Text = Load_Text(reader, MAX_LABEL);
		button.Tip = Load_Text(reader, MAX_TEXT);
		button.IsEnabled = reader.Byte() != 0;
		button.IsPressed = reader.Byte() != 0;
		button.HasTarget = reader.Byte() != 0;
		prompts.Buttons.emplace(number, std::move(button));
	}
}


void RuntimeClass::ImplClass::Describe_Prompts(std::vector<std::string> & lines) const
{
	for (auto const & [number, question] : Questions) {
		lines.push_back(Scripts[question.Script].Name + " question " + std::to_string(number) + " " + question.ID + " house "
			+ std::to_string(question.House) + " due " + std::to_string(question.Due));
	}
	for (auto const & [number, button] : Buttons) {
		lines.push_back(Scripts[button.Script].Name + " button " + std::to_string(number) + " " + button.ID + " house "
			+ std::to_string(button.House) + (button.IsEnabled ? " enabled" : " disabled"));
	}
}

}
