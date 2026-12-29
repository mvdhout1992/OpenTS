/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests which targets make an anti-aircraft projectile explode early, and at what distance.
//
// Needs no game data.

#include "aafuse.h"

#include "doctest/doctest.h"

namespace {

// Half a cell, the limit BulletClass::Is_Forced_To_Explode uses.
constexpr int LIMIT = 128;

constexpr AntiAirTarget FLYING_AIRCRAFT = {.IsAircraft = true, .IsInAir = true};
constexpr AntiAirTarget LANDED_AIRCRAFT = {.IsAircraft = true};
constexpr AntiAirTarget HIGH_JUMPJET_INFANTRY = {.IsFlyingJumpjetInfantry = true, .IsInAir = true};
constexpr AntiAirTarget LOW_JUMPJET_INFANTRY = {.IsFlyingJumpjetInfantry = true};
constexpr AntiAirTarget OTHER_IN_AIR = {.IsInAir = true};
constexpr AntiAirTarget OTHER_NOT_IN_AIR = {};

void Check_Limit(AntiAirTarget const & target)
{
	CHECK(Is_Anti_Air_Fuse_Tripped(target, 0, LIMIT));
	CHECK(Is_Anti_Air_Fuse_Tripped(target, LIMIT - 1, LIMIT));
	CHECK_FALSE(Is_Anti_Air_Fuse_Tripped(target, LIMIT, LIMIT));
	CHECK_FALSE(Is_Anti_Air_Fuse_Tripped(target, LIMIT + 1, LIMIT));
}

}


TEST_CASE("an aircraft sets off the projectile below the limit, landed or not")
{
	Check_Limit(FLYING_AIRCRAFT);
	Check_Limit(LANDED_AIRCRAFT);
}


TEST_CASE("jumpjet infantry in flight set off the projectile below the limit at any height")
{
	Check_Limit(HIGH_JUMPJET_INFANTRY);
	Check_Limit(LOW_JUMPJET_INFANTRY);
}


TEST_CASE("any other object sets off the projectile below the limit only while it is in the air")
{
	Check_Limit(OTHER_IN_AIR);
	CHECK_FALSE(Is_Anti_Air_Fuse_Tripped(OTHER_NOT_IN_AIR, 0, LIMIT));
}
