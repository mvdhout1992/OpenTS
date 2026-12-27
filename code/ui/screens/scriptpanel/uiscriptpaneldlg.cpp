/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "_command.h"
#include "_map.h"
#include "_ui.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "init.h"
#include "modscript.h"
#include "mouse.h"
#include "nettiming.h"
#include "ownrdraw.h"
#include "script/scriptruntime.h"
#include "session.h"
#include "ui/screens/scriptpanel/uiscriptpanel.h"
#include "ui/uishell.h"
#include "ui/uiview.h"
#include "vox.h"

#include <algorithm>
#include <map>
#include <memory>


namespace
{

// A click waits at most this long for its event before it can be tried again.
constexpr NetTiming::Milliseconds UI_SCRIPT_PENDING_LIMIT = 10000;

// A new question ignores clicks for this long, because it can appear under the pointer.
constexpr NetTiming::Milliseconds UI_SCRIPT_QUESTION_GUARD = 500;


struct UIScriptPending
{
	int Answer = 0;
	int QueuedFrame = 0;
	NetTiming::Milliseconds QueuedAt = 0;
};


std::unique_ptr<UIScriptPanelPresenterClass> Presenter;
std::unique_ptr<UIViewClass> View;
std::map<int, UIScriptPending> Pending;
int ShownQuestion = 0;
NetTiming::Milliseconds ShownAt = 0;
bool OpenFailed = false;

// The button that waits for a click on the map, or zero.
int TargetButton = 0;


NetTiming::Milliseconds Now(void)
{
	return(NetTiming::Default_Clock().Now());
}


void Send_Click(int number, int answer)
{
	if (Pending.contains(number)) {
		return;
	}
	OutList.push_back(EventClass::Script_Click(PlayerPtr->HeapID, number, answer));
	Pending[number] = UIScriptPending{answer, Frame, Now()};
}


bool Is_Map_Busy(void)
{
	return(Map.PendingObject != NULL || Map.IsTargettingMode != SUPER_NONE || Map.IsRepairMode || Map.IsSellMode || Map.IsPowerMode || Map.IsWaypointMode);
}


/// <summary>
/// Lets the player choose the button's target on the map. A second press on the same button
/// stops that. Everything else that waits for a click on the map ends, as for a superweapon.
/// </summary>
void Start_Target(int number)
{
	if (TargetButton == number) {
		TargetButton = 0;
		return;
	}
	TargetButton = 0;
	Map.IsTargettingMode = SUPER_NONE;
	Map.Repair_Mode_Control(0);
	Map.Sell_Mode_Control(0);
	Map.Power_Mode_Control(0);
	Map.Waypoint_Mode_Control(0);
	Map.PendingObjectPtr = NULL;
	Map.PendingObject = NULL;
	Map.PendingHouse = HOUSE_NONE;
	Map.Set_Cursor_Shape(NULL);
	Unselect_All();
	TargetButton = number;
	Speak(VOX_SELECT_TARGET);
}


std::string Key_Name(int place)
{
	std::string const name = "ScriptButton_" + std::to_string(place);
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (name == HotkeyCommands.Fetch_By_Position(index)->Get_Unique_Name()) {
			return(Build_Hotkey_String((KeyNumType)HotkeyCommands.Fetch_ID_By_Position(index)));
		}
	}
	return("");
}


class UIScriptPanelEngineServiceClass : public UIScriptPanelServiceClass
{
	public:
		virtual void Answer(int question, int answer) override
		{
			Send_Click(question, answer);
		}

		virtual void Press(int button) override
		{
			Script::PanelType const panel = ModScript::Panel(*PlayerPtr);
			auto const entry = std::find_if(panel.Buttons.begin(), panel.Buttons.end(), [&](Script::PanelType::ButtonType const & each) {
				return(each.Number == button);
			});
			if (entry != panel.Buttons.end() && entry->HasTarget) {
				Start_Target(button);
			} else {
				TargetButton = 0;
				Send_Click(button, 0);
			}
		}
};


UIScriptPanelEngineServiceClass Service;


/// <summary>
/// Returns the click that is still on its way for the question or button, or NULL when its
/// event has had time to run.
/// </summary>
UIScriptPending const * Find_Pending(int number)
{
	auto const entry = Pending.find(number);
	if (entry == Pending.end()) {
		return(NULL);
	}
	int const due = entry->second.QueuedFrame + (int)Session.MaxAhead + (int)Session.FrameSendRate;
	if (Frame > due + 1 || NetTiming::Milliseconds_Have_Elapsed(entry->second.QueuedAt, Now(), UI_SCRIPT_PENDING_LIMIT)) {
		Pending.erase(entry);
		return(NULL);
	}
	return(&entry->second);
}


UIScriptPanelState Build_State(Script::PanelType const & panel)
{
	UIScriptPanelState state;
	state.Question = panel.Question;
	if (panel.Question != 0) {
		if (panel.Question != ShownQuestion) {
			ShownAt = Now();
		}
		UIScriptPending const * const pending = Find_Pending(panel.Question);
		state.Locked = pending != NULL || !NetTiming::Milliseconds_Have_Elapsed(ShownAt, Now(), UI_SCRIPT_QUESTION_GUARD);
		state.Text = panel.Text;
		for (std::string const & text : panel.Answers) {
			int const index = (int)state.Answers.size();
			state.Answers.push_back({index, text, pending != NULL && pending->Answer == index});
		}
		state.Timed = panel.Frames > 0;
		if (state.Timed) {
			state.TimeLeft = (int)((long long)panel.FramesLeft * 100 / panel.Frames);
		}
	}
	ShownQuestion = panel.Question;

	for (Script::PanelType::ButtonType const & button : panel.Buttons) {
		bool const isenabled = button.IsEnabled && Find_Pending(button.Number) == NULL;
		state.Buttons.push_back({button.Number, button.Text, UI_Script_Panel_Tip(button.Tip), isenabled,
			Key_Name((int)state.Buttons.size() + 1), button.Number == TargetButton});
	}
	return(state);
}


bool Can_Show(void)
{
	return(GameActive && PlayerPtr != NULL && SpecialDialog == SDLG_NONE && !UIShell.Screen_Shown());
}


void Take_Down(void)
{
	if (View != nullptr) {
		UIShell.Hide_Modeless(*View);
		View.reset();
	}
	Presenter.reset();
	TargetButton = 0;
}


// Forgets the target when the player starts something else or the button is gone.
void Check_Target(Script::PanelType const & panel)
{
	bool const iswaiting = std::any_of(panel.Buttons.begin(), panel.Buttons.end(), [](Script::PanelType::ButtonType const & button) {
		return(button.Number == TargetButton && button.IsEnabled && button.HasTarget);
	});
	if (!iswaiting || Is_Map_Busy()) {
		TargetButton = 0;
	}
}

}


/// <summary>
/// Shows the local player's open question and buttons, sends the clicks, and takes the panel
/// down when there is nothing to click. Each loop that renders the map calls it once per pass.
/// </summary>
void UI_Script_Panel_Update(void)
{
	if (!Can_Show()) {
		Take_Down();
		return;
	}

	if (Presenter != nullptr) {
		Presenter->Drain();
	}

	Script::PanelType const panel = ModScript::Panel(*PlayerPtr);
	if (panel.Question == 0 && panel.Buttons.empty()) {
		Take_Down();
		ShownQuestion = 0;
		OpenFailed = false;
		return;
	}

	Check_Target(panel);
	UIScriptPanelState state = Build_State(panel);
	if (View != nullptr) {
		if (state != Presenter->State) {
			Presenter->State = std::move(state);
			View->Sync();
		}
		return;
	}

	if (OpenFailed) {
		return;
	}
	Presenter = std::make_unique<UIScriptPanelPresenterClass>(Service);
	Presenter->State = std::move(state);
	View = UI_Script_Panel_View(*Presenter);
	if (!UIShell.Show_Modeless(*View)) {
		DebugString("UI: the script panel did not open, so questions take their default answers\n");
		View.reset();
		Presenter.reset();
		OpenFailed = true;
	}
}


/// <summary>
/// Takes the panel down and forgets the clicks that are on their way. The next update shows it
/// again when the match goes on.
/// </summary>
void UI_Script_Panel_Close(void)
{
	Take_Down();
	Pending.clear();
	ShownQuestion = 0;
	OpenFailed = false;
}


void UI_Script_Panel_Press(int place)
{
	if (Presenter == nullptr || !Can_Show() || place < 1 || place > (int)Presenter->State.Buttons.size()) {
		return;
	}
	UIScriptPanelButton const & button = Presenter->State.Buttons[place - 1];
	if (button.Enabled) {
		Service.Press(button.Number);
	}
}


bool UI_Script_Panel_Targeting(void)
{
	return(TargetButton != 0);
}


/// <summary>
/// Sends the cell to the button that waits for it. A click outside the map is ignored, and the
/// button keeps waiting.
/// </summary>
void UI_Script_Panel_Choose_Target(Cell const & cell)
{
	if (TargetButton != 0 && Map.In_Local_Radar(cell)) {
		Send_Click(TargetButton, Script::Pack_Cell({cell.X, cell.Y}));
		TargetButton = 0;
	}
}


void UI_Script_Panel_Cancel_Target(void)
{
	TargetButton = 0;
}
