/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "crc.h"
#include "ftimer.h"
#include "stimer.h"
#include "timer.h"

#include <algorithm>


// The damage delay of an animation type without DamageRate: damage is due at each frame advance.
constexpr int ANIM_DAMAGE_WITH_FRAMES = -1;


/// <summary>
/// Converts a DamageRate value to the number of game frames between two rounds of damage.
/// </summary>
/// <param name="rate">The value read, or -1 when the key is absent.</param>
/// <param name="current">The delay to keep when the value is -1.</param>
/// <returns>Returns 0, which means no periodic damage, for 0, any other negative value and a rate
/// above TICKS_PER_MINUTE.</returns>
constexpr int Anim_Damage_Delay(int rate, int current)
{
	if (rate == -1) {
		return(current);
	}
	return(rate > 0 ? TICKS_PER_MINUTE / rate : 0);
}


// Decides when a playing animation adds its type's Damage.
class AnimDamageTimer
{
	public:
		// Starts a full wait, for a new animation or one that turned into another type.
		void Restart(int delay) {Timer = std::max(delay, 0);}

		bool Is_Due(int delay, bool has_advanced);

		void Compute_CRC(CRCEngine & crc) const {crc((int)Timer);}

		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(Timer);
		}

	private:
		CDTimerClass<FrameTimerClass> Timer;
};


/// <summary>
/// Reports whether damage is due in this game frame and, when the type has its own delay, starts
/// the next wait.
/// </summary>
/// <param name="delay">The type's damage delay, as Anim_Damage_Delay returns it.</param>
/// <param name="has_advanced">Did the animation advance to another frame in this game frame?</param>
inline bool AnimDamageTimer::Is_Due(int delay, bool has_advanced)
{
	if (delay == ANIM_DAMAGE_WITH_FRAMES) {
		return(has_advanced);
	}
	if (delay == 0 || Timer != 0) {
		return(false);
	}
	Timer = delay;
	return(true);
}
