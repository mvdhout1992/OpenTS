/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <optional>


// CellClass::Reduce_Wall removes a wall given this damage, whatever its damage stage.
constexpr int WALL_REMOVAL_DAMAGE = -1;


// Returns the damage an explosion passes to CellClass::Reduce_Wall, or nothing when its warhead
// leaves the wall alone. An absolute warhead needs no other wall flag, but a strength of zero never
// removes a wall.
constexpr std::optional<int> Explosion_Wall_Damage(int strength, bool damages, bool absolute)
{
	if (absolute && strength != 0) {
		return(WALL_REMOVAL_DAMAGE);
	}
	if (damages) {
		return(strength);
	}
	return(std::nullopt);
}
