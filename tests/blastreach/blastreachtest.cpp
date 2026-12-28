/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests which distances an explosion reaches with and without its edge, and which aircraft count
// at half their distance.
//
// Needs no game data.

#include "blastreach.h"

#include "doctest/doctest.h"

#include <initializer_list>

namespace {

// One and a half cells, the range Explosion_Damage uses.
constexpr int RANGE = 384;

constexpr bool IN_AIR = true;
constexpr bool LANDED = false;

}


TEST_CASE("only the edge setting reaches a distance equal to the range")
{
	CHECK(Is_Within_Blast(RANGE - 1, RANGE, false));
	CHECK_FALSE(Is_Within_Blast(RANGE, RANGE, false));
	CHECK_FALSE(Is_Within_Blast(RANGE + 1, RANGE, false));

	CHECK(Is_Within_Blast(RANGE - 1, RANGE, true));
	CHECK(Is_Within_Blast(RANGE, RANGE, true));
	CHECK_FALSE(Is_Within_Blast(RANGE + 1, RANGE, true));
}


TEST_CASE("an aircraft in the air always counts at half its distance")
{
	CHECK(Blast_Aircraft_Distance(200, IN_AIR, true) == 100);
	CHECK(Blast_Aircraft_Distance(200, IN_AIR, false) == 100);
	CHECK(Blast_Aircraft_Distance(201, IN_AIR, false) == 100);
}


TEST_CASE("a landed aircraft keeps its true distance only when its halving is off")
{
	CHECK(Blast_Aircraft_Distance(200, LANDED, true) == 100);
	CHECK(Blast_Aircraft_Distance(200, LANDED, false) == 200);
}


TEST_CASE("the two settings do not affect each other")
{
	for (bool include_edge : {false, true}) {
		CHECK(Is_Within_Blast(Blast_Aircraft_Distance(RANGE, LANDED, true), RANGE, include_edge));
		CHECK(Is_Within_Blast(Blast_Aircraft_Distance(RANGE, LANDED, false), RANGE, include_edge) == include_edge);
		CHECK(Is_Within_Blast(Blast_Aircraft_Distance(2 * RANGE, IN_AIR, false), RANGE, include_edge) == include_edge);
	}
}
