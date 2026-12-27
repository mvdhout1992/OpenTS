/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Runs a mod's Lua scripts identically on every machine in a network game.
//
// The game queues events as things happen and calls Run_Frame once per frame, after the game
// logic and before the frame's checksum. Only the before_ events run a script in the middle of
// the game logic, and those scripts cannot change the game.

#pragma once

#include "script/scripthost.h"
#include "script/scriptvalue.h"
#include "sha256.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace Script
{
	enum class EventKind : std::uint8_t {
		MATCH_START,
		MATCH_LOADED,
		BEFORE_DAMAGE,
		DAMAGED,
		DESTROYED,
		CREATED,
		CAPTURED,
		HOUSE_DEFEATED,
		TRIGGER,
		ANSWER,
		BUTTON,
		BEFORE_BUILD,
		PRODUCTION_STARTED,
		PRODUCTION_FINISHED,
		PRODUCTION_CANCELLED,
		SUPERWEAPON_FIRED,
		CRATE_TAKEN,
		BEFORE_CAPTURE,
		BEFORE_SUPERWEAPON,
		BEFORE_CRATE,
		AREA_ENTERED,
		AREA_LEFT,
		PROMOTED,
		ENTERED_TRANSPORT,
		LEFT_TRANSPORT,
		SOLD,
		REPAIRED,
		POWER_LOW,
		POWER_RESTORED,
		ALLIANCE_MADE,
		ALLIANCE_BROKEN,

		COUNT
	};

	using FieldType = std::variant<std::int64_t, std::string, ObjectType, HouseType, CellType>;

	struct EventType
	{
		EventKind Kind = EventKind::MATCH_START;
		std::vector<std::pair<std::string, FieldType>> Fields;

		// The first handler that has not run yet. It is above zero only for an event that the
		// frame limit interrupted.
		int NextHandler = 0;

		// Only this script's handlers run, or every script's when it is below zero.
		int Script = -1;
	};

	// What the handlers of a before_ event decided together.
	struct DecisionType
	{
		// The number that the event was about, with every change applied. It is never negative.
		int Amount = 0;
		bool IsCanceled = false;

		// The first text that a handler gave when it canceled, or empty.
		std::string Reason;

		// The first text that a handler gave to e:choose, or empty.
		std::string Choice;
	};

	// Raised by one when scripts can use something new, so that they can ask for it.
	inline constexpr int API_VERSION = 1;

	// What one player can click: the open question and the player's buttons. The numbers name
	// them in RuntimeClass::Press.
	struct PanelType
	{
		struct ButtonType
		{
			int Number = 0;
			std::string Text;
			std::string Tip;
			bool IsEnabled = true;

			// A press then needs the cell that the player clicked, as Pack_Cell gives it.
			bool HasTarget = false;

			bool operator==(ButtonType const &) const = default;
		};

		// Zero when no question is open.
		int Question = 0;
		std::string Text;
		std::vector<std::string> Answers;

		// Both are zero for a question without a time limit.
		int Frames = 0;
		int FramesLeft = 0;

		std::vector<ButtonType> Buttons;

		bool operator==(PanelType const &) const = default;
	};

	// Puts a cell in the answer of a click on a button with a target.
	int Pack_Cell(CellType cell);

	struct SourceType
	{
		std::string Name;
		std::string Text;
	};

	// Instruction limits count work, never time, so a slow machine and a fast one stop a
	// script at the same point.
	struct LimitsType
	{
		int LoadInstructions = 1000000;
		int HandlerInstructions = 100000;
		int FrameInstructions = 1000000;
		int HandlerFailures = 5;
		int StateEntries = 65536;
		int Timers = 4096;
		std::size_t QueuedEvents = 8192;
		std::size_t Memory = 64 * 1024 * 1024;
	};


	class RuntimeClass
	{
		public:
			explicit RuntimeClass(HostClass & host, LimitsType const & limits = LimitsType());
			~RuntimeClass(void);
			RuntimeClass(RuntimeClass const &) = delete;
			RuntimeClass & operator = (RuntimeClass const &) = delete;

			// Call Load once, with the scripts in the mod's order. After a failure the match
			// must not start.
			bool Load(std::vector<SourceType> const & sources, std::string & error);

			bool Has_Handlers(EventKind kind) const;
			void Queue(EventType event);

			// Gives one object's data to another that takes its place in the game.
			void Move_Object_Data(int from, int to);

			// These run handlers at once. The handlers cannot change the game.
			int Before_Damage(int target, int source, int amount, std::string const & warhead);
			DecisionType Before_Build(int house, std::string const & type, int price);

			// For the other before_ events, which a handler can only cancel.
			DecisionType Decide(EventType const & event);

			void Run_Frame(void);

			// Every machine must make the same calls to Press in the same frame.
			bool Press(int house, int number, int answer);
			PanelType Panel(int house) const;

			// Empty while the scripts can run. After that no script runs again. The checksum
			// covers it, so a machine whose scripts stopped alone goes out of sync at once.
			std::string const & Stop_Reason(void) const;

			std::uint32_t Checksum(int frame) const;

			void Save(std::vector<std::uint8_t> & bytes) const;
			bool Restore(std::span<std::uint8_t const> bytes, std::string & error);

			struct FileType
			{
				std::string Name;
				SHA256Class::DigestType Digest;
			};
			std::vector<FileType> const & Files(void) const;

			// For the out-of-sync report: the latest calls that changed the game, oldest
			// first, and every script's saved data.
			std::vector<std::string> Recent_Calls(void) const;
			std::vector<std::string> Describe_State(void) const;

			// The instructions that the scripts used in the last frame.
			int Last_Frame_Instructions(void) const;

			class ImplClass;

		private:
			std::unique_ptr<ImplClass> Impl;
	};
}
