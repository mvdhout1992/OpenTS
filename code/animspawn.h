/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "typelist.h"

#include <algorithm>
#include <climits>

class AbstractClass;
class AnimTypeClass;
class CRCEngine;


// The animations a type creates at one event of its sequence. The number lists match Anims by
// position; an entry a list lacks reads as 1, or as 0 in Delays, and extra entries are unused.
struct AnimSpawnList
{
	// Holds NULL in place of a type that no longer exists.
	TypeList<AnimTypeClass const *> Anims;

	TypeList<int> Counts;
	TypeList<int> Minimums;
	TypeList<int> Maximums;

	// Counted in frames of the animation that creates the others.
	TypeList<int> Delays;

	int Pick_Count(int index, int (*pick)(int, int)) const;
	int Start_Delay(int index, int rate) const;

	void Detach(AbstractClass const * target);
	void Compute_CRC(CRCEngine & crc) const;

	template<typename S>
	void Serialize(S & stream)
	{
		stream.Serialize(Anims);
		stream.Serialize(Counts);
		stream.Serialize(Minimums);
		stream.Serialize(Maximums);
		stream.Serialize(Delays);
	}

	private:
		static int Entry(TypeList<int> const & list, int index, int missing) {return(index < list.Count() ? list[index] : missing);}
};


/// <summary>
/// Returns how many animations of the entry to create; zero or less means none. Any Counts list
/// overrides the bounds of every entry. The bounds may be in either order.
/// </summary>
/// <param name="pick">Picks a random number between two bounds; called only when they differ.</param>
inline int AnimSpawnList::Pick_Count(int index, int (*pick)(int, int)) const
{
	if (Counts.Count() > 0) {
		return(Entry(Counts, index, 1));
	}

	int const low = Entry(Minimums, index, 1);
	int const high = Entry(Maximums, index, 1);
	return((low == high) ? low : pick(std::min(low, high), std::max(low, high)));
}


/// <summary>
/// Returns the game frames to wait before the entry's animations start. A negative delay reads as
/// zero, because an animation given one would never start or end.
/// </summary>
/// <param name="rate">The game frames each frame of the creating animation lasts.</param>
inline int AnimSpawnList::Start_Delay(int index, int rate) const
{
	long long const delay = (long long)Entry(Delays, index, 0) * rate;
	return((int)std::clamp<long long>(delay, 0, INT_MAX));
}
