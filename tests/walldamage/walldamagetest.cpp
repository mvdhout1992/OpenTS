/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests what an explosion passes to the wall in its cell, with and without a warhead that removes
// walls outright.
//
// Needs no game data.

#include "walldamage.h"

#include "doctest/doctest.h"

#include <initializer_list>
#include <optional>

namespace {

constexpr bool DAMAGES = true;
constexpr bool ABSOLUTE_DESTROYER = true;

}


TEST_CASE("without the absolute flag a wall takes the explosion's own strength")
{
	for (int strength : {-50, -1, 0, 1, 149, 150, 1000}) {
		CHECK(Explosion_Wall_Damage(strength, DAMAGES, false) == std::optional<int>(strength));
	}
}


TEST_CASE("a warhead with no wall flag leaves the wall alone")
{
	for (int strength : {-50, -1, 0, 1, 1000}) {
		CHECK_FALSE(Explosion_Wall_Damage(strength, false, false).has_value());
	}
}


TEST_CASE("an absolute warhead removes the wall at any nonzero strength")
{
	for (int strength : {-50, -1, 1, 149, 150, 1000}) {
		CHECK(Explosion_Wall_Damage(strength, DAMAGES, ABSOLUTE_DESTROYER) == std::optional<int>(WALL_REMOVAL_DAMAGE));
		CHECK(Explosion_Wall_Damage(strength, false, ABSOLUTE_DESTROYER) == std::optional<int>(WALL_REMOVAL_DAMAGE));
	}
}


TEST_CASE("an absolute warhead removes nothing at zero strength")
{
	CHECK(Explosion_Wall_Damage(0, DAMAGES, ABSOLUTE_DESTROYER) == std::optional<int>(0));
	CHECK_FALSE(Explosion_Wall_Damage(0, false, ABSOLUTE_DESTROYER).has_value());
}
