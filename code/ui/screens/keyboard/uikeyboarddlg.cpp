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
#include "_ui.h"
#include "ccfile.h"
#include "ccini.h"
#include "command.h"
#include "dbgprint.h"
#include "hotkeyini.h"
#include "index.h"
#include "inihost.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "msgbox.h"
#include "ownrdraw.h"
#include "ui/screens/keyboard/uikeyboard.h"
#include "ui/uienginehost.h"
#include "ui/uishell.h"
#include "ui/uiview.h"
#include "vector.h"


namespace
{

void Fetch_Bindings(std::vector<UIHotkeyBinding> & bindings)
{
	bindings.clear();

	for (int position = 0; position < HotkeyCommands.Count(); position++) {
		CommandClass const * command = HotkeyCommands.Fetch_By_Position(position);
		for (int index = 0; index < AllCommands.Count(); index++) {
			if (AllCommands[index] == command) {
				bindings.push_back({ HotkeyCommands.Fetch_ID_By_Position(position), index });
				break;
			}
		}
	}
}


void Fetch_File_Bindings(std::vector<HotkeyBinding> & bindings)
{
	std::vector<UIHotkeyBinding> held;
	Fetch_Bindings(held);

	bindings.clear();
	for (UIHotkeyBinding const & binding : held) {
		bindings.push_back({ binding.Key, binding.Command });
	}
}


class UIKeyboardEngineServiceClass : public UIKeyboardServiceClass
{
	public:
		virtual std::string Key_Name(int key) override
		{
			return(Build_Hotkey_String((KeyNumType)key));
		}

		virtual bool Confirm_Reset(void) override
		{
			return(WWMessageBox()._Process(TXT_RESET_HOTKEYS, 1, TXT_YES, TXT_NO, TXT_NONE, false) == 0);
		}

		virtual void Reset(std::vector<UIHotkeyBinding> & bindings) override
		{
			DebugString("Deleting users KEYBOARD.INI\n");
			CCFileClass file("KEYBOARD.INI");
			file.Delete();
			Init_Hotkeys();
			Fetch_Bindings(bindings);
		}

		virtual void Save(std::vector<UIHotkeyBinding> const & bindings) override
		{
			std::vector<HotkeyBinding> before;
			Fetch_File_Bindings(before);

			HotkeyCommands.Clear();
			for (UIHotkeyBinding const & binding : bindings) {
				if (binding.Key != 0 && binding.Command >= 0 && binding.Command < AllCommands.Count()) {
					HotkeyCommands.Add_Index(binding.Key, AllCommands[binding.Command]);
				}
			}

			// A file that names others keeps the lines naming them, and gains only the changes.
			CCFileClass source("KEYBOARD.INI");
			INIClass current;
			INIHostClass host;
			host.Load(current, source);
			if (host.Names_Files()) {
				std::vector<HotkeyBinding> after;
				Fetch_File_Bindings(after);

				std::vector<HotkeyLine> lines;
				for (int index = 0; index < current.Entry_Count("Hotkey"); index++) {
					char const * entry = current.Get_Entry("Hotkey", index);
					lines.push_back({entry, current.Get_Int("Hotkey", entry, 0), Hotkey_Command_Index(entry)});
				}

				std::vector<std::string> names;
				for (int index = 0; index < AllCommands.Count(); index++) {
					names.push_back(AllCommands[index]->Get_Unique_Name());
				}

				for (HotkeyLine const & line : Changed_Hotkey_Lines(lines, before, after, names)) {
					current.Put_Int("Hotkey", line.Name.c_str(), line.Key);
				}

				CCFileClass file("KEYBOARD.INI");
				host.Save(current, file);
				return;
			}

			CCINIClass ini;
			ini.Clear();
			for (int position = 0; position < HotkeyCommands.Count(); position++) {
				CommandClass const * command = HotkeyCommands.Fetch_By_Position(position);
				ini.Put_Int("Hotkey", command->Get_Unique_Name(), HotkeyCommands.Fetch_ID_By_Position(position));
			}

			CCFileClass file("KEYBOARD.INI");
			ini.Save(file, false);
		}
};

UIKeyboardEngineServiceClass _Service;

}


UIKeyboardServiceClass & UI_Keyboard_Service(void)
{
	return(_Service);
}


void UI_Keyboard_State(UIKeyboardState & state)
{
	state = UIKeyboardState();

	for (int index = 0; index < AllCommands.Count(); index++) {
		CommandClass const * command = AllCommands[index];

		UIHotkeyCommand entry;
		char const * category = command->Get_Category();
		entry.Category = (category != NULL) ? category : "";
		char const * name = command->Get_Display_Name();
		entry.Name = (name != NULL) ? name : "";
		char const * description = command->Get_Description();
		entry.Description = (description != NULL) ? description : "";
		state.Commands.push_back(entry);
	}

	Fetch_Bindings(state.Bindings);
}


void UI_Keyboard_Dialog(void)
{
	UIKeyboardState state;
	UI_Keyboard_State(state);

	UIKeyboardPresenterClass presenter(UI_Keyboard_Service(), state);
	std::unique_ptr<UIViewClass> view = UI_Keyboard_View(presenter);

	UI_Run_Modal(*view);
}
