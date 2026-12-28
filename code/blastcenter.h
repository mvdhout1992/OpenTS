/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"


// Returns the center of the impact cell at the impact's height above the ground, so that impacts
// on the ground of a slope cell share one position too.
inline Coord Blast_Cell_Center(Coord const & impact, LEPTON impact_ground, LEPTON center_ground)
{
	return(Coord(impact.As_Cell(), impact.Z - impact_ground + center_ground));
}
