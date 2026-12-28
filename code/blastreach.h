/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// Returns the distance an explosion uses for an aircraft: half the true distance, except that an
// aircraft on the ground keeps the true distance when halve_landed is false.
constexpr int Blast_Aircraft_Distance(int distance, bool in_air, bool halve_landed)
{
	return((in_air || halve_landed) ? distance / 2 : distance);
}


constexpr bool Is_Within_Blast(int distance, int range, bool include_edge)
{
	return(include_edge ? distance <= range : distance < range);
}
