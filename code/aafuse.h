/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// What an anti-aircraft projectile's early explosion depends on in its target.
struct AntiAirTarget
{
	bool IsAircraft;

	// Infantry with the jumpjet locomotor in control, at any height above zero.
	bool IsFlyingJumpjetInfantry;

	bool IsInAir;
};


constexpr bool Is_Anti_Air_Fuse_Target(AntiAirTarget const & target)
{
	return(target.IsAircraft || target.IsFlyingJumpjetInfantry || target.IsInAir);
}


// Reports whether a projectile this far from its target explodes early; one exactly at the limit
// flies on.
constexpr bool Is_Anti_Air_Fuse_Tripped(AntiAirTarget const & target, int distance, int limit)
{
	return(Is_Anti_Air_Fuse_Target(target) && distance < limit);
}
