/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "script/scriptvalue.h"

#include <cstring>
#include <type_traits>
#include <utility>

namespace Script
{

namespace {

enum TagType : std::uint8_t {
	TAG_NIL,
	TAG_FALSE,
	TAG_TRUE,
	TAG_INTEGER,
	TAG_TEXT,
	TAG_TABLE,
};

}


ValueType const * TableClass::Find(KeyType const & key) const
{
	auto const found = Values.find(key);
	return(found == Values.end() ? nullptr : &found->second);
}


/// <summary>
/// Stores a value under the key, or removes the key when the value is empty. A table that is
/// replaced or removed is marked removed.
/// </summary>
void TableClass::Set(KeyType const & key, ValueType value)
{
	auto const found = Values.find(key);
	if (found != Values.end()) {
		if (TablePtr const * const old = std::get_if<TablePtr>(&found->second)) {
			(*old)->Mark_Removed();
		}
	}

	std::int64_t const * const index = std::get_if<std::int64_t>(&key);

	if (std::holds_alternative<std::monostate>(value)) {
		if (found != Values.end()) {
			Values.erase(found);
			if (index != nullptr && *index >= 1 && *index <= Sequence) {
				Sequence = *index - 1;
			}
		}
		return;
	}

	Values.insert_or_assign(key, std::move(value));

	if (index != nullptr && *index == Sequence + 1) {
		do {
			Sequence++;
		} while (Values.contains(KeyType(Sequence + 1)));
	}
}


/// <summary>
/// Exchanges the contents of two tables, so that a script's own reference to this table sees
/// the new contents.
/// </summary>
void TableClass::Swap(TableClass & that)
{
	Values.swap(that.Values);
	std::swap(Sequence, that.Sequence);
}


void TableClass::Mark_Removed(void)
{
	IsRemoved = true;
	for (auto const & entry : Values) {
		if (TablePtr const * const table = std::get_if<TablePtr>(&entry.second)) {
			(*table)->Mark_Removed();
		}
	}
}


int TableClass::Count(void) const
{
	int count = 0;
	for (auto const & entry : Values) {
		count += Count_Entries(entry.second);
	}
	return(count);
}


/// <summary>
/// Returns how many entries a value takes up in the table that holds it: one, plus the
/// entries inside it when it is a table itself.
/// </summary>
int Count_Entries(ValueType const & value)
{
	if (std::holds_alternative<std::monostate>(value)) {
		return(0);
	}
	TablePtr const * const table = std::get_if<TablePtr>(&value);
	return(1 + (table != nullptr ? (*table)->Count() : 0));
}


void HashClass::Add(void const * data, std::size_t size)
{
	unsigned char const * const bytes = static_cast<unsigned char const *>(data);
	for (std::size_t index = 0; index < size; index++) {
		State = (State ^ bytes[index]) * 1099511628211ull;
	}
}


void HashClass::Add(std::int64_t value)
{
	std::uint64_t const bits = std::uint64_t(value);
	for (int shift = 0; shift < 64; shift += 8) {
		State = (State ^ ((bits >> shift) & 0xFF)) * 1099511628211ull;
	}
}


void HashClass::Add(std::string const & text)
{
	Add(std::int64_t(text.size()));
	Add(text.data(), text.size());
}


void WriterClass::Integer(std::int64_t value)
{
	std::uint64_t const bits = std::uint64_t(value);
	for (int shift = 0; shift < 64; shift += 8) {
		Byte(std::uint8_t(bits >> shift));
	}
}


void WriterClass::Text(std::string const & value)
{
	Integer(std::int64_t(value.size()));
	Raw(value.data(), value.size());
}


void WriterClass::Raw(void const * data, std::size_t size)
{
	std::uint8_t const * const bytes = static_cast<std::uint8_t const *>(data);
	Bytes.insert(Bytes.end(), bytes, bytes + size);
}


void WriterClass::Value(ValueType const & value)
{
	if (bool const * const flag = std::get_if<bool>(&value)) {
		Byte(*flag ? TAG_TRUE : TAG_FALSE);
	} else if (std::int64_t const * const number = std::get_if<std::int64_t>(&value)) {
		Byte(TAG_INTEGER);
		Integer(*number);
	} else if (std::string const * const text = std::get_if<std::string>(&value)) {
		Byte(TAG_TEXT);
		Text(*text);
	} else if (TablePtr const * const table = std::get_if<TablePtr>(&value)) {
		Byte(TAG_TABLE);
		Integer(std::int64_t((*table)->Entries().size()));
		for (auto const & [key, entry] : (*table)->Entries()) {
			Value(std::visit([](auto const & item) {return(ValueType(item));}, key));
			Value(entry);
		}
	} else {
		Byte(TAG_NIL);
	}
}


std::uint8_t ReaderClass::Byte(void)
{
	std::uint8_t value = 0;
	Raw(&value, 1);
	return(value);
}


std::int64_t ReaderClass::Integer(void)
{
	std::uint8_t bytes[8] = {};
	Raw(bytes, sizeof(bytes));
	std::uint64_t bits = 0;
	for (int index = 0; index < 8; index++) {
		bits |= std::uint64_t(bytes[index]) << (index * 8);
	}
	return(std::int64_t(bits));
}


/// <summary>
/// Reads a number that must lie in the range, and returns the low end when it does not.
/// </summary>
std::int64_t ReaderClass::Integer(std::int64_t low, std::int64_t high)
{
	std::int64_t const value = Integer();
	if (!IsValid || value < low || value > high) {
		Fail();
		return(low);
	}
	return(value);
}


std::string ReaderClass::Text(void)
{
	std::int64_t const size = Integer(0, std::int64_t(Bytes.size() - Position));
	if (!IsValid || std::size_t(size) > Bytes.size() - Position) {
		Fail();
		return(std::string());
	}
	std::string value(std::size_t(size), '\0');
	Raw(value.data(), value.size());
	return(value);
}


bool ReaderClass::Raw(void * data, std::size_t size)
{
	if (!IsValid || size > Bytes.size() - Position) {
		Fail();
		return(false);
	}
	if (size != 0) {
		std::memcpy(data, Bytes.data() + Position, size);
	}
	Position += size;
	return(true);
}


ValueType ReaderClass::Value(int depth)
{
	switch (Byte()) {
		case TAG_NIL:
			return(ValueType());

		case TAG_FALSE:
			return(ValueType(false));

		case TAG_TRUE:
			return(ValueType(true));

		case TAG_INTEGER:
			return(ValueType(Integer()));

		case TAG_TEXT:
			return(ValueType(Text()));

		case TAG_TABLE: {
			if (depth >= MAX_TABLE_DEPTH) {
				break;
			}
			TablePtr const table = std::make_shared<TableClass>();
			std::int64_t const count = Integer(0, std::int64_t(Bytes.size()));
			for (std::int64_t index = 0; index < count && IsValid; index++) {
				ValueType const key = Value(depth + 1);
				ValueType entry = Value(depth + 1);
				if (std::holds_alternative<std::monostate>(entry)) {
					Fail();
				} else if (bool const * const flag = std::get_if<bool>(&key)) {
					table->Set(KeyType(*flag), std::move(entry));
				} else if (std::int64_t const * const number = std::get_if<std::int64_t>(&key)) {
					table->Set(KeyType(*number), std::move(entry));
				} else if (std::string const * const text = std::get_if<std::string>(&key)) {
					table->Set(KeyType(*text), std::move(entry));
				} else {
					Fail();
				}
			}
			return(ValueType(table));
		}

		default:
			break;
	}
	Fail();
	return(ValueType());
}


void Describe(std::vector<std::string> & lines, std::string const & path, ValueType const & value)
{
	if (TablePtr const * const table = std::get_if<TablePtr>(&value)) {
		if ((*table)->Entries().empty()) {
			lines.push_back(path + " = {}");
		}
		for (auto const & [key, entry] : (*table)->Entries()) {
			std::string name;
			if (std::string const * const text = std::get_if<std::string>(&key)) {
				name = "." + *text;
			} else if (std::int64_t const * const number = std::get_if<std::int64_t>(&key)) {
				name = "[" + std::to_string(*number) + "]";
			} else {
				name = std::get<bool>(key) ? "[true]" : "[false]";
			}
			Describe(lines, path + name, entry);
		}
	} else if (bool const * const flag = std::get_if<bool>(&value)) {
		lines.push_back(path + (*flag ? " = true" : " = false"));
	} else if (std::int64_t const * const number = std::get_if<std::int64_t>(&value)) {
		lines.push_back(path + " = " + std::to_string(*number));
	} else if (std::string const * const text = std::get_if<std::string>(&value)) {
		lines.push_back(path + " = \"" + *text + "\"");
	} else {
		lines.push_back(path + " = nil");
	}
}

}
