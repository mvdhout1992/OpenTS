/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The panel at the left edge of the map with a script's question and buttons.

#pragma once

#include "ui/uiscreen.h"

#include <memory>
#include <string>
#include <vector>

class Cell;
class UIViewClass;


struct UIScriptPanelAnswer
{
	int Index = 0;
	std::string Text;
	bool Chosen = false;

	bool operator==(UIScriptPanelAnswer const &) const = default;
};


struct UIScriptPanelButton
{
	int Number = 0;
	std::string Text;
	std::string Tip;
	bool Enabled = false;

	// The name of the player's hotkey, or empty.
	std::string Key;

	// Set while the player chooses this button's target on the map.
	bool Targeting = false;

	bool operator==(UIScriptPanelButton const &) const = default;
};


struct UIScriptPanelState
{
	// Zero when no question is open.
	int Question = 0;
	std::string Text;
	std::vector<UIScriptPanelAnswer> Answers;
	bool Locked = false;

	// The part of the time that is left, from 0 to 100, for a question with a time limit.
	bool Timed = false;
	int TimeLeft = 0;

	std::vector<UIScriptPanelButton> Buttons;

	bool operator==(UIScriptPanelState const &) const = default;
};


// The game side of the panel. Numbers are the ones that the scripts gave.
class UIScriptPanelServiceClass
{
	public:
		virtual ~UIScriptPanelServiceClass(void) = default;
		virtual void Answer(int question, int answer) = 0;
		virtual void Press(int button) = 0;
};


class UIScriptPanelPresenterClass : public UIPresenterClass
{
	public:
		explicit UIScriptPanelPresenterClass(UIScriptPanelServiceClass & service);
		virtual void Execute(UIIntent const & intent) override;
		virtual void Refresh(void) override;

		UIScriptPanelState State;

	private:
		UIScriptPanelServiceClass & Service;
};


std::string UI_Script_Panel_Tip(std::string const & text);
std::unique_ptr<UIViewClass> UI_Script_Panel_View(UIScriptPanelPresenterClass & presenter);

// Engine side, in uiscriptpaneldlg.cpp.
void UI_Script_Panel_Update(void);
void UI_Script_Panel_Close(void);

// Presses the player's button in this place, counted from 1, as a click on it does.
void UI_Script_Panel_Press(int place);

// While a button waits for its target, the next click on the map goes to Choose_Target.
bool UI_Script_Panel_Targeting(void);
void UI_Script_Panel_Choose_Target(Cell const & cell);
void UI_Script_Panel_Cancel_Target(void);
