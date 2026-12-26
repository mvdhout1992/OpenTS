/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Lua includes this file through LUA_USER_H. It replaces every part of Lua whose result can
// differ between two machines that run the same script, because a network game goes out of
// sync when one does.

#pragma once

#include <cstring>
#include <limits>

// Enables the guarded changes to Lua's own sources, which README.md lists.
#define OPENTS_LUA 1

// The longest string a script can make. One instruction can copy a whole string, so this
// bounds the time that the instruction limit does not see.
#define OPENTS_LUA_MAXSTRING 16384

extern "C" double musl_pow(double, double);

inline double OpenTS_Lua_Pow(double x, double y)
{
	double const result = musl_pow(x, y);
	return(result == result ? result : std::numeric_limits<double>::quiet_NaN());
}

// Table order follows the hash seed. Lua takes it from the clock and an address.
#define luai_makeseed() 0x4F54534Cu

// table.sort picks pivots for large arrays from the same source.
#define l_randomizePivot(L) 0u

// The C runtime compares strings by the machine's locale.
#define l_strcoll(a, b) std::strcmp((a), (b))
#undef lua_getlocaledecpoint
#define lua_getlocaledecpoint() '.'

#define luai_numpow(L, a, b) ((void)L, OpenTS_Lua_Pow((a), (b)))
