/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The data a script may keep: whole numbers, text, true or false, and tables of these. It
// lives outside Lua, in key order, so saving, hashing and listing it give the same bytes on
// every machine.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace Script
{
	class TableClass;
	using TablePtr = std::shared_ptr<TableClass>;

	// The variant orders keys by type first: false, true, numbers, then text by byte value.
	using KeyType = std::variant<bool, std::int64_t, std::string>;
	using ValueType = std::variant<std::monostate, bool, std::int64_t, std::string, TablePtr>;

	// Tables nest at most this deep, which also stops a table that contains itself.
	constexpr int MAX_TABLE_DEPTH = 32;

	class TableClass
	{
		public:
			using EntriesType = std::map<KeyType, ValueType>;

			EntriesType const & Entries(void) const {return(Values);}
			std::int64_t Length(void) const {return(Sequence);}
			ValueType const * Find(KeyType const & key) const;
			void Set(KeyType const & key, ValueType value);
			void Swap(TableClass & that);

			// A removed table can still be held by a script's local variable. It is no longer
			// saved or hashed, so the script may not change it.
			bool Is_Removed(void) const {return(IsRemoved);}
			void Mark_Removed(void);

			// The number of entries in this table and every table inside it.
			int Count(void) const;

		private:
			EntriesType Values;
			std::int64_t Sequence = 0;
			bool IsRemoved = false;
	};

	int Count_Entries(ValueType const & value);


	// FNV-1a. It detects differences between machines and is not meant to resist tampering.
	class HashClass
	{
		public:
			explicit HashClass(std::uint64_t start = 14695981039346656037ull) : State(start) {}

			void Add(void const * data, std::size_t size);
			void Add(std::int64_t value);
			void Add(std::string const & text);
			std::uint64_t Value(void) const {return(State);}
			std::uint32_t Folded(void) const {return(std::uint32_t(State ^ (State >> 32)));}

		private:
			std::uint64_t State;
	};


	class WriterClass
	{
		public:
			void Byte(std::uint8_t value) {Bytes.push_back(value);}
			void Integer(std::int64_t value);
			void Text(std::string const & value);
			void Raw(void const * data, std::size_t size);
			void Value(ValueType const & value);

			std::vector<std::uint8_t> Bytes;
	};


	// Reads what WriterClass wrote. After the first malformed or missing item every read
	// returns an empty value and Is_Valid stays false.
	class ReaderClass
	{
		public:
			explicit ReaderClass(std::span<std::uint8_t const> bytes) : Bytes(bytes) {}

			std::uint8_t Byte(void);
			std::int64_t Integer(void);
			std::int64_t Integer(std::int64_t low, std::int64_t high);
			std::string Text(void);
			bool Raw(void * data, std::size_t size);
			ValueType Value(int depth = 0);

			void Fail(void) {IsValid = false;}
			bool Is_Valid(void) const {return(IsValid);}
			bool Is_At_End(void) const {return(Position == Bytes.size());}

		private:
			std::span<std::uint8_t const> Bytes;
			std::size_t Position = 0;
			bool IsValid = true;
	};

	// Adds one line per entry, in key order, each starting with the path to the entry.
	void Describe(std::vector<std::string> & lines, std::string const & path, ValueType const & value);
}
