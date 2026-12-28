/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks how DamageRate converts to a delay and in which game frames an animation's damage is due,
// with and without the key and across a change to the Next type.
//
// Needs no game data.

#include "animdamage.h"
#include "animstage.h"

#include "doctest/doctest.h"

#include <climits>
#include <vector>

// The game frame counter that the timers read. The harness advances it by hand.
int Frame = 0;

namespace {

using Frames = std::vector<int>;

struct Playing
{
	AnimStageClass Stage;
	AnimDamageTimer Damage;
	int DamageDelay;

	// Game frames since creation in which the animation advanced, and in which damage was due.
	Frames Advanced;
	Frames Damaged;

	int Start = Frame;

	Playing(int rate, int damage_delay) : DamageDelay(damage_delay)
	{
		AnimSequence seq;
		seq.Stages = 1000;
		seq.LoopEnd = 1000;
		Stage.Begin(seq, rate, 1, 0);
		Damage.Restart(damage_delay);
	}

	// The order in which AnimClass::AI skips the first pass, advances the stage and asks for damage.
	void Run(int frames)
	{
		for (int i = 0; i < frames; i++) {
			Frame++;
			if (Stage.Skip_First_Pass()) {
				continue;
			}
			bool const advanced = Stage.Advance();
			if (Damage.Is_Due(DamageDelay, advanced)) {
				Damaged.push_back(Frame - Start);
			}
			if (advanced) {
				Advanced.push_back(Frame - Start);
			}
		}
	}

	void Turn_Into(int rate, int damage_delay)
	{
		AnimSequence seq;
		seq.Stages = 1000;
		seq.LoopEnd = 1000;
		Stage.Chain(seq, rate, 1);
		DamageDelay = damage_delay;
		Damage.Restart(damage_delay);
	}
};

}


TEST_CASE("a rate converts to whole game frames, rounded down")
{
	CHECK(Anim_Damage_Delay(900, ANIM_DAMAGE_WITH_FRAMES) == 1);
	CHECK(Anim_Damage_Delay(450, ANIM_DAMAGE_WITH_FRAMES) == 2);
	CHECK(Anim_Damage_Delay(200, ANIM_DAMAGE_WITH_FRAMES) == 4);
	CHECK(Anim_Damage_Delay(1, ANIM_DAMAGE_WITH_FRAMES) == 900);
}


TEST_CASE("a rate that gives no whole game frame turns the damage off")
{
	for (int rate : {0, -2, -900, INT_MIN, 901, INT_MAX}) {
		CAPTURE(rate);
		CHECK(Anim_Damage_Delay(rate, ANIM_DAMAGE_WITH_FRAMES) == 0);
	}
}


TEST_CASE("an absent key or -1 keeps the delay the type has")
{
	CHECK(Anim_Damage_Delay(-1, ANIM_DAMAGE_WITH_FRAMES) == ANIM_DAMAGE_WITH_FRAMES);
	CHECK(Anim_Damage_Delay(-1, 0) == 0);
	CHECK(Anim_Damage_Delay(-1, 15) == 15);
}


TEST_CASE("without the key damage is due exactly when the animation advances")
{
	Playing anim(3, ANIM_DAMAGE_WITH_FRAMES);
	anim.Run(12);
	CHECK(anim.Damaged == Frames{3, 6, 9, 12});
	CHECK(anim.Damaged == anim.Advanced);
}


TEST_CASE("the damage delay changes how often damage is due but not the playback")
{
	Playing slow(2, 5);
	slow.Run(15);
	CHECK(slow.Damaged == Frames{5, 10, 15});

	Playing fast(2, 3);
	fast.Run(15);
	CHECK(fast.Damaged == Frames{3, 6, 9, 12, 15});

	CHECK(slow.Advanced == Frames{2, 4, 6, 8, 10, 12, 14});
	CHECK(fast.Advanced == slow.Advanced);
}


TEST_CASE("the playback rate does not change how often damage is due")
{
	Playing slow(7, 4);
	Playing still(0, 4);
	int const start = Frame;
	slow.Run(12);
	Frame = start;
	still.Run(12);
	CHECK(slow.Damaged == Frames{4, 8, 12});
	CHECK(still.Damaged == slow.Damaged);
	CHECK(still.Advanced.empty());
}


TEST_CASE("a delay of zero never makes damage due")
{
	Playing anim(1, 0);
	anim.Run(50);
	CHECK(anim.Damaged.empty());
	CHECK(anim.Advanced.size() == 49);
}


TEST_CASE("a change to the Next type starts a full wait of that type")
{
	Playing anim(2, 10);
	anim.Run(8);
	CHECK(anim.Damaged.empty());

	SUBCASE("with its own delay")
	{
		anim.Turn_Into(2, 6);
		anim.Run(12);
		CHECK(anim.Damaged == Frames{14, 20});
	}

	SUBCASE("with the same delay")
	{
		anim.Turn_Into(2, 10);
		anim.Run(12);
		CHECK(anim.Damaged == Frames{18});
	}

	SUBCASE("without the key")
	{
		anim.Turn_Into(3, ANIM_DAMAGE_WITH_FRAMES);
		anim.Run(6);
		CHECK(anim.Damaged == Frames{11, 14});
	}

	SUBCASE("without periodic damage")
	{
		anim.Turn_Into(2, 0);
		anim.Run(20);
		CHECK(anim.Damaged.empty());
	}
}
