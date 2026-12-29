/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks which frames a MiddleFrame list names and when a playing animation runs its Middle
// events for them: at the start, on loops, in reverse, across pauses, chaining and saves.
//
// Needs no game data.

#include "always.h"

#include "animmiddle.h"
#include "animstage.h"
#include "savestream.h"

#include "doctest/doctest.h"

#include <string>
#include <vector>

// The game frame counter that the stage timer reads. The harness advances it by hand.
int Frame = 0;

// The version stamp that the save stream expects.
unsigned int ExpectedGameVersion = 0;

namespace {

using Frames = std::vector<int>;

AnimMiddleFrames List(char const * text)
{
	AnimMiddleFrames frames;
	CHECK(frames.Read(text).empty());
	return(frames);
}

AnimSequence Plain(int stages, int loops = 1)
{
	AnimSequence seq;
	seq.Stages = stages;
	seq.LoopEnd = stages;
	seq.Loops = loops;
	return(seq);
}

// Follows the order in which AnimClass starts, advances and loops, and records the frame of each
// Middle event. Pause stands for the random loop delay.
struct Player
{
	AnimMiddleFrames List;
	AnimSequence Seq;
	int ImageFrames;
	int Pause = 0;
	AnimStageClass Stage = {};
	AnimMiddleProgress Progress = {};
	Frames Events = {};
	bool IsEnded = false;

	void Create(int delay = 0)
	{
		Stage.Begin(Seq, 1, Seq.Loops, delay);
		if (Stage.Delay == 0) {
			Start();
		}
	}

	void Start(void)
	{
		if (Progress.Is_Start_Due(List, ImageFrames)) {
			Events.push_back(0);
		}
		Reach();
	}

	void Reach(void)
	{
		int const frame = Seq.Start + Stage.Playback.Fetch_Stage();
		if (Progress.Is_Frame_Due(frame, List, ImageFrames)) {
			Events.push_back(frame);
		}
	}

	void Chain(AnimMiddleFrames const & list, AnimSequence const & seq, int image_frames)
	{
		List = list;
		Seq = seq;
		ImageFrames = image_frames;
		IsEnded = false;
		Progress.Restart();
		Stage.Chain(Seq, 1, Seq.Loops);
		Start();
	}

	void Step(void)
	{
		Frame++;
		if (IsEnded || Stage.Skip_First_Pass()) {
			return;
		}
		if (Stage.Delay != 0) {
			if (Stage.Wait()) {
				Start();
			}
			return;
		}
		if (!Stage.Advance()) {
			return;
		}
		Reach();
		switch (Stage.Check_End(Seq)) {
			case AnimStageResult::LOOPED:
				Stage.Delay = Pause;
				if (Stage.Delay == 0) {
					Reach();
				}
				break;

			case AnimStageResult::ENDED:
				IsEnded = true;
				break;

			default:
				break;
		}
	}

	Frames const & Run(int steps = 200)
	{
		for (int i = 0; i < steps && !IsEnded; i++) {
			Step();
		}
		return(Events);
	}
};

template<typename T>
std::vector<unsigned char> Save(T & object)
{
	std::vector<unsigned char> buffer;
	SaveStreamClass stream(buffer, SaveStreamClass::MODE_SAVE);
	stream.Serialize(object);
	CHECK_FALSE(stream.Was_Error());
	return(buffer);
}

template<typename T>
void Load(std::vector<unsigned char> buffer, T & object)
{
	SaveStreamClass stream(buffer, SaveStreamClass::MODE_LOAD);
	stream.Serialize(object);
	CHECK_FALSE(stream.Was_Error());
}

int Checksum(AnimMiddleFrames const & frames, int image_frames)
{
	CRCEngine crc;
	frames.Compute_CRC(crc, image_frames);
	return(crc());
}

int Checksum(AnimMiddleProgress const & progress)
{
	CRCEngine crc;
	progress.Compute_CRC(crc);
	return(crc());
}

}


TEST_CASE("an unread list is not set, and none is a set but empty list")
{
	AnimMiddleFrames frames;
	CHECK_FALSE(frames.Is_Set());
	CHECK_FALSE(frames.Contains(0, 10));

	for (char const * text : {"none", "<none>", " None "}) {
		AnimMiddleFrames const empty = List(text);
		CHECK(empty.Is_Set());
		CHECK(empty.Resolve(10).empty());
	}
	CHECK(Checksum(frames, 10) != Checksum(List("none"), 10));
}


TEST_CASE("the halfway entry follows the image and repeated frames count once")
{
	AnimMiddleFrames const frames = List("0,2,2,-1");
	CHECK(frames.Resolve(10) == Frames{0, 2, 5});
	CHECK(frames.Resolve(30) == Frames{0, 2, 15});
	CHECK(frames.Resolve(5) == Frames{0, 2});
	CHECK(frames.Resolve(1) == Frames{0});
}


TEST_CASE("without an image only the halfway entry names no frame")
{
	AnimMiddleFrames const frames = List("0,2,2,-1");
	CHECK(frames.Resolve(0) == Frames{0, 2});
	CHECK(frames.Beyond_Image(0).empty());
	CHECK(List("-1").Resolve(0).empty());
}


TEST_CASE("invalid entries are refused and the others stay")
{
	AnimMiddleFrames frames;
	CHECK(frames.Read("3, -2,x,4x, 1.5,,7") == std::vector<std::string>{"-2", "x", "4x", "1.5", ""});
	CHECK(frames.Resolve(10) == Frames{3, 7});

	CHECK(frames.Resolve(7) == Frames{3});
	CHECK(frames.Beyond_Image(7) == Frames{7});
	CHECK_FALSE(frames.Contains(7, 7));

	CHECK(frames.Read("99999999999").size() == 1);
	CHECK(frames.Is_Set());
	CHECK(frames.Resolve(10).empty());
}


TEST_CASE("each listed frame has one event per pass")
{
	Player anim{List("0,2,2,-1"), Plain(10), 10};
	anim.Create();
	CHECK(anim.Events == Frames{0});
	CHECK(anim.Run() == Frames{0, 2, 5});
}


TEST_CASE("an image that arrives after the start gives the halfway frame its event")
{
	Player anim{List("0,2,2,-1"), Plain(10), 0};
	anim.Create();
	anim.Run(3);
	CHECK(anim.Events == Frames{0, 2});
	anim.ImageFrames = 10;
	CHECK(anim.Run() == Frames{0, 2, 5});
}


TEST_CASE("a loop repeats every event but the one for frame 0")
{
	Player anim{List("0,2,2,-1"), Plain(10, 3), 10};
	anim.Create();
	CHECK(anim.Run() == Frames{0, 2, 5, 2, 5, 2, 5});
}


TEST_CASE("a loop start is reached by the jump, and a frame outside the loop is skipped")
{
	Player anim{List("1,4"), Plain(8, 3), 8};
	anim.Seq.LoopStart = 4;
	anim.Seq.LoopEnd = 6;
	anim.Create();
	CHECK(anim.Run() == Frames{1, 4, 4, 4});
}


TEST_CASE("a pause between loops holds back the event of the frame it returns to")
{
	Player anim{List("0,2"), Plain(4, 2), 4};
	anim.Seq.LoopStart = 2;
	anim.Pause = 3;
	anim.Create();
	while (anim.Stage.Delay == 0) {
		anim.Step();
	}
	CHECK(anim.Events == Frames{0, 2});
	anim.Step();
	anim.Step();
	CHECK(anim.Events == Frames{0, 2});
	anim.Step();
	CHECK(anim.Events == Frames{0, 2, 2});
	CHECK(anim.Run() == Frames{0, 2, 2});
}


TEST_CASE("a start delay holds back the start events")
{
	Player anim{List("0,1"), Plain(4), 4};
	anim.Create(2);
	CHECK(anim.Events.empty());
	CHECK(anim.Run() == Frames{0, 1});
}


TEST_CASE("the first frame of a later start frame is reached at the start")
{
	Player anim{List("3,5"), Plain(4), 10};
	anim.Seq.Start = 3;
	anim.Create();
	CHECK(anim.Events == Frames{3});
	CHECK(anim.Run() == Frames{3, 5});
}


TEST_CASE("reverse play reaches the frames in descending order on every loop")
{
	Player anim{List("0,2,2,-1"), Plain(8, 2), 8};
	anim.Seq.IsReverse = true;
	anim.Create();
	CHECK(anim.Run() == Frames{0, 4, 2, 4, 2});
}


TEST_CASE("a ping-pong animation reaches a frame in both directions")
{
	Player anim{List("0,2"), Plain(4, 2), 5};
	anim.Seq.IsPingPong = true;
	anim.Create();
	CHECK(anim.Run(12) == Frames{0, 2, 2, 2});
}


TEST_CASE("a frame that is held has one event")
{
	Player anim{List("3"), Plain(10), 10};
	anim.Create();
	anim.Run(4);
	CHECK(anim.Events == Frames{3});
	anim.Stage.Playback.Set_Step(0);
	CHECK(anim.Run(20) == Frames{3});
}


TEST_CASE("a frame that play steps over has no event")
{
	Player anim{List("3,4"), Plain(10), 10};
	anim.Create();
	anim.Stage.Playback.Set_Step(2);
	CHECK(anim.Run() == Frames{4});
}


TEST_CASE("an empty list has no events")
{
	Player anim{List("none"), Plain(6, 3), 6};
	anim.Create();
	CHECK(anim.Run().empty());
}


TEST_CASE("the next type in a chain starts anew, even when it is the same type")
{
	Player anim{List("0,2"), Plain(4), 4};
	anim.Create();
	anim.Run();
	CHECK(anim.IsEnded);
	anim.Chain(anim.List, anim.Seq, 4);
	CHECK(anim.Run() == Frames{0, 2, 0, 2});
}


TEST_CASE("a loaded animation repeats no event, whichever step it was saved after")
{
	Player whole{List("0,2,2,-1"), Plain(10, 3), 10};
	whole.Pause = 2;
	whole.Create();
	Frames const expected = whole.Run();
	REQUIRE(expected == Frames{0, 2, 5, 2, 5, 2, 5});

	for (int step = 0; step < 40; step++) {
		CAPTURE(step);
		Player saved{List("0,2,2,-1"), Plain(10, 3), 10};
		saved.Pause = 2;
		saved.Create();
		saved.Run(step);

		Player loaded{AnimMiddleFrames(), saved.Seq, saved.ImageFrames, saved.Pause};
		Load(Save(saved.List), loaded.List);
		Load(Save(saved.Progress), loaded.Progress);
		loaded.Stage = saved.Stage;
		loaded.Events = saved.Events;
		loaded.IsEnded = saved.IsEnded;
		CHECK(Checksum(loaded.List, 10) == Checksum(saved.List, 10));
		CHECK(Checksum(loaded.Progress) == Checksum(saved.Progress));
		CHECK(loaded.Run() == expected);
	}
}


TEST_CASE("a save keeps the halfway entry and tells an unset list from an empty one")
{
	AnimMiddleFrames const halfway = List("-1");
	AnimMiddleFrames copy = halfway;
	AnimMiddleFrames loaded;
	Load(Save(copy), loaded);
	CHECK(loaded.Resolve(10) == Frames{5});
	CHECK(loaded.Resolve(20) == Frames{10});

	AnimMiddleFrames unset;
	Load(Save(unset), loaded);
	CHECK_FALSE(loaded.Is_Set());

	AnimMiddleFrames empty = List("none");
	Load(Save(empty), loaded);
	CHECK(loaded.Is_Set());
	CHECK(loaded.Resolve(10).empty());
}


TEST_CASE("the checksum covers the list, the image it resolves with and the progress")
{
	CHECK(Checksum(List("2"), 10) != Checksum(List("3"), 10));
	CHECK(Checksum(List("-1"), 10) != Checksum(List("-1"), 20));

	AnimMiddleFrames const frames = List("0,2");
	AnimMiddleProgress progress;
	int const fresh = Checksum(progress);
	CHECK(progress.Is_Start_Due(frames, 10));
	int const started = Checksum(progress);
	CHECK(started != fresh);
	CHECK(progress.Is_Frame_Due(2, frames, 10));
	CHECK(Checksum(progress) != started);
	progress.Restart();
	CHECK(Checksum(progress) == fresh);
}
