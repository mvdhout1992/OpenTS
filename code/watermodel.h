/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "land.hh"


// Is a vehicle here low enough over open water to be drawn with its water model? The height and
// the level height are both in leptons.
constexpr bool Is_On_Water_Surface(LandType land, bool on_bridge, int height_agl, int level_height)
{
	return(land == LAND_WATER && !on_bridge && height_agl < level_height);
}
