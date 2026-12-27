/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "ui/screens/scriptpanel/uiscriptpanel.h"

#include "ui/rml/rmlview.h"

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/StringUtilities.h>
#include <algorithm>


UIScriptPanelPresenterClass::UIScriptPanelPresenterClass(UIScriptPanelServiceClass & service) :
	Service(service)
{
}


void UIScriptPanelPresenterClass::Execute(UIIntent const & intent)
{
	if (intent.Name == "answer") {
		if (State.Question != 0 && !State.Locked && intent.Value >= 0 && intent.Value < (int)State.Answers.size()) {
			Service.Answer(State.Question, intent.Value);
		}

	} else if (intent.Name == "press") {
		auto const button = std::find_if(State.Buttons.begin(), State.Buttons.end(), [&](UIScriptPanelButton const & entry) {
			return(entry.Number == intent.Value);
		});
		if (button != State.Buttons.end() && button->Enabled) {
			Service.Press(button->Number);
		}
	}
}


void UIScriptPanelPresenterClass::Refresh(void)
{
}


/// <summary>
/// Escapes a script's tooltip, because the view sets a tooltip as markup.
/// </summary>
std::string UI_Script_Panel_Tip(std::string const & text)
{
	std::string escaped = Rml::StringUtilities::EncodeRml(text);
	for (std::size_t at = escaped.find("{{"); at != std::string::npos; at = escaped.find("{{", at + 1)) {
		escaped.insert(at + 1, " ");
	}
	return(escaped);
}


namespace
{

class UIScriptPanelViewClass : public UIRmlViewClass
{
	public:
		explicit UIScriptPanelViewClass(UIScriptPanelPresenterClass & presenter) :
			UIRmlViewClass(presenter, "scriptpanel.rml", "scriptpanel"),
			Data(presenter)
		{
		}

		// The panel can open at any time, so it must not take the keys from another screen.
		virtual void Show(bool) override
		{
			if (Document() != nullptr) {
				Document()->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
			}
		}

		virtual void Sync(void) override
		{
			Asking = Data.State.Question != 0;
			TimeWidth = std::to_string(Data.State.TimeLeft) + "%";
			Model.DirtyVariable("asking");
			Model.DirtyVariable("text");
			Model.DirtyVariable("answers");
			Model.DirtyVariable("locked");
			Model.DirtyVariable("timed");
			Model.DirtyVariable("timewidth");
			Model.DirtyVariable("buttons");
		}

	protected:
		virtual bool Bind(Rml::DataModelConstructor & model) override
		{
			Rml::StructHandle<UIScriptPanelAnswer> answer = model.RegisterStruct<UIScriptPanelAnswer>();
			Rml::StructHandle<UIScriptPanelButton> button = model.RegisterStruct<UIScriptPanelButton>();
			if (!answer || !button) {
				return(false);
			}
			answer.RegisterMember("index", &UIScriptPanelAnswer::Index);
			answer.RegisterMember("text", &UIScriptPanelAnswer::Text);
			answer.RegisterMember("chosen", &UIScriptPanelAnswer::Chosen);
			button.RegisterMember("number", &UIScriptPanelButton::Number);
			button.RegisterMember("text", &UIScriptPanelButton::Text);
			button.RegisterMember("tip", &UIScriptPanelButton::Tip);
			button.RegisterMember("enabled", &UIScriptPanelButton::Enabled);
			button.RegisterMember("key", &UIScriptPanelButton::Key);
			button.RegisterMember("targeting", &UIScriptPanelButton::Targeting);

			UIScriptPanelState & state = Data.State;
			return(model.RegisterArray<std::vector<UIScriptPanelAnswer>>()
				&& model.RegisterArray<std::vector<UIScriptPanelButton>>()
				&& model.Bind("asking", &Asking)
				&& model.Bind("text", &state.Text)
				&& model.Bind("answers", &state.Answers)
				&& model.Bind("locked", &state.Locked)
				&& model.Bind("timed", &state.Timed)
				&& model.Bind("timewidth", &TimeWidth)
				&& model.Bind("buttons", &state.Buttons));
		}

		// Every key belongs to the game, also after a click has given a button the focus.
		virtual void ProcessEvent(Rml::Event & event) override
		{
			if (event.GetId() != Rml::EventId::Keydown && event.GetId() != Rml::EventId::Textinput) {
				UIRmlViewClass::ProcessEvent(event);
			}
		}

	private:
		UIScriptPanelPresenterClass & Data;
		bool Asking = false;
		Rml::String TimeWidth = "0%";
};

}


std::unique_ptr<UIViewClass> UI_Script_Panel_View(UIScriptPanelPresenterClass & presenter)
{
	return(std::make_unique<UIScriptPanelViewClass>(presenter));
}
