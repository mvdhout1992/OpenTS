/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks how many animations a StartAnims, MiddleAnims or EndAnims entry creates, how long each
// waits, and which frame rate the wait uses when the last loop ends.
//
// Needs no game data.

#include "animspawn.h"
#include "animstage.h"

#include "doctest/doctest.h"

#include <climits>

// The game frame counter that the stage timer reads. The harness advances it by hand.
int Frame = 0;

namespace {

int Picks = 0;
int PickedLow = 0;
int PickedHigh = 0;

int Pick_High(int low, int high)
{
	Picks++;
	PickedLow = low;
	PickedHigh = high;
	return(high);
}

struct PickFixture
{
	PickFixture(void) {Picks = 0; PickedLow = 0; PickedHigh = 0;}
	AnimSpawnList List;
};

// Game frames from an animation's creation until its start effects run.
int Frames_Until_Start(int delay)
{
	AnimSequence seq;
	seq.Stages = 4;
	seq.LoopEnd = 4;
	AnimStageClass stage;
	stage.Begin(seq, 1, 1, delay);
	if (stage.Delay == 0) {
		return(0);
	}
	stage.Skip_First_Pass();
	int frames = 1;
	while (!stage.Wait()) {
		frames++;
	}
	return(frames);
}

}


TEST_CASE_FIXTURE(PickFixture, "An entry with no numbers creates one animation at once and picks no random number")
{
	CHECK(List.Pick_Count(0, Pick_High) == 1);
	CHECK(List.Start_Delay(0, 3) == 0);
	CHECK(Picks == 0);
}


TEST_CASE_FIXTURE(PickFixture, "A count overrides the bounds and picks no random number")
{
	List.Counts = {2, 0};
	List.Minimums = {5, 5};
	List.Maximums = {9, 9};
	CHECK(List.Pick_Count(0, Pick_High) == 2);
	CHECK(List.Pick_Count(1, Pick_High) == 0);
	CHECK(Picks == 0);
}


TEST_CASE_FIXTURE(PickFixture, "A count list that is too short gives the other entries one, not their bounds")
{
	List.Counts = {4};
	List.Minimums = {5, 5};
	List.Maximums = {9, 9};
	CHECK(List.Pick_Count(1, Pick_High) == 1);
	CHECK(Picks == 0);
}


TEST_CASE_FIXTURE(PickFixture, "Different bounds pick one random number between them")
{
	List.Minimums = {2, 3};
	List.Maximums = {6, 3};
	CHECK(List.Pick_Count(0, Pick_High) == 6);
	CHECK(Picks == 1);
	CHECK(PickedLow == 2);
	CHECK(PickedHigh == 6);

	CHECK(List.Pick_Count(1, Pick_High) == 3);
	CHECK(Picks == 1);
}


TEST_CASE_FIXTURE(PickFixture, "Reversed bounds are put in order")
{
	List.Minimums = {6};
	List.Maximums = {2};
	CHECK(List.Pick_Count(0, Pick_High) == 6);
	CHECK(PickedLow == 2);
	CHECK(PickedHigh == 6);
}


TEST_CASE_FIXTURE(PickFixture, "A bound that is missing reads as one")
{
	List.Maximums = {4};
	CHECK(List.Pick_Count(0, Pick_High) == 4);
	CHECK(PickedLow == 1);

	List.Maximums.Clear();
	List.Minimums = {3};
	CHECK(List.Pick_Count(0, Pick_High) == 3);
	CHECK(PickedLow == 1);
	CHECK(PickedHigh == 3);
}


TEST_CASE_FIXTURE(PickFixture, "A delay is counted in frames of the creating animation")
{
	List.Delays = {5, -2, INT_MAX};
	CHECK(List.Start_Delay(0, 1) == 5);
	CHECK(List.Start_Delay(0, 3) == 15);
	CHECK(List.Start_Delay(0, 0) == 0);
	CHECK(List.Start_Delay(1, 3) == 0);
	CHECK(List.Start_Delay(2, 3) == INT_MAX);
	CHECK(List.Start_Delay(3, 3) == 0);

	CHECK(Frames_Until_Start(List.Start_Delay(0, 3)) == 15);
	CHECK(Frames_Until_Start(List.Start_Delay(1, 3)) == 0);
}


TEST_CASE_FIXTURE(PickFixture, "When the last loop ends, a delay still uses the rate of the type that ended")
{
	AnimSequence seq;
	seq.Stages = 2;
	seq.LoopEnd = 2;
	AnimSequence next;
	next.Stages = 2;
	next.LoopEnd = 2;
	List.Delays = {2};

	AnimStageClass stage;
	stage.Begin(seq, 4, 2, 0);

	int loops = 0;
	AnimStageResult result = AnimStageResult::PLAYING;
	for (int i = 0; i < 100 && result != AnimStageResult::ENDED; i++) {
		Frame++;
		if (stage.Advance()) {
			result = stage.Check_End(seq);
			loops += (result == AnimStageResult::LOOPED);
		}
	}

	REQUIRE(result == AnimStageResult::ENDED);
	CHECK(loops == 1);
	CHECK(List.Start_Delay(0, stage.Playback.Fetch_Rate()) == 8);

	stage.Chain(next, 1, 1);
	CHECK(List.Start_Delay(0, stage.Playback.Fetch_Rate()) == 2);
}
