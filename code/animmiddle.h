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

#include <algorithm>
#include <charconv>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>


// The frames at which an animation type runs its Middle effects, as its MiddleFrame key lists
// them. The functions that take image_frames expect the frame count of the type's current image,
// or 0 while it has none.
class AnimMiddleFrames
{
	public:
		// The entry that stands for the halfway frame of the image.
		static constexpr int HALFWAY = -1;

		std::vector<std::string> Read(std::string_view text);

		// False while no MiddleFrame has been read; an empty list counts as set.
		bool Is_Set(void) const {return(Entries.has_value());}

		bool Contains(int frame, int image_frames) const;
		std::vector<int> Resolve(int image_frames) const;
		std::vector<int> Beyond_Image(int image_frames) const;

		void Compute_CRC(CRCEngine & crc, int image_frames) const;

		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(Entries);
		}

	private:
		static std::optional<int> Resolve_Entry(int entry, int image_frames);

		// As written, because the image that HALFWAY refers to can load later or change.
		std::optional<std::vector<int>> Entries;
};


// Which Middle events of its MiddleFrame list a playing animation has had since its type started.
class AnimMiddleProgress
{
	public:
		// Forgets the events of the previous type when the animation turns into another one.
		void Restart(void) {*this = AnimMiddleProgress();}

		bool Is_Start_Due(AnimMiddleFrames const & frames, int image_frames);
		bool Is_Frame_Due(int frame, AnimMiddleFrames const & frames, int image_frames);

		void Compute_CRC(CRCEngine & crc) const;

		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(LastFrame);
			stream.Serialize(IsStarted);
		}

	private:
		// The frame last reached, or -1 when the type has reached none.
		int LastFrame = -1;

		bool IsStarted = false;
};


/// <summary>
/// Replaces the list with comma separated frame numbers. "none" gives an empty list.
/// </summary>
/// <returns>Returns the entries that were refused: those that are neither a whole number of 0 or
/// more nor HALFWAY.</returns>
inline std::vector<std::string> AnimMiddleFrames::Read(std::string_view text)
{
	auto const trim = [](std::string_view part) {
		std::size_t const first = part.find_first_not_of(" \t");
		if (first == std::string_view::npos) {
			return(std::string_view());
		}
		return(part.substr(first, part.find_last_not_of(" \t") - first + 1));
	};

	std::vector<std::string> refused;
	std::vector<int> & entries = Entries.emplace();

	std::string const whole(trim(text));
	if (_stricmp(whole.c_str(), "none") == 0 || _stricmp(whole.c_str(), "<none>") == 0) {
		return(refused);
	}

	for (std::size_t start = 0; start <= text.size();) {
		std::size_t const end = std::min(text.find(',', start), text.size());
		std::string_view const token = trim(text.substr(start, end - start));
		start = end + 1;

		int value = 0;
		auto const [stop, error] = std::from_chars(token.data(), token.data() + token.size(), value);
		if (error == std::errc() && stop == token.data() + token.size() && (value >= 0 || value == HALFWAY)) {
			entries.push_back(value);
		} else {
			refused.emplace_back(token);
		}
	}
	return(refused);
}


// Without an image HALFWAY names no frame, and a frame number cannot be checked against its count.
inline std::optional<int> AnimMiddleFrames::Resolve_Entry(int entry, int image_frames)
{
	if (image_frames <= 0) {
		return(entry != HALFWAY ? std::optional<int>(entry) : std::nullopt);
	}

	int const frame = (entry == HALFWAY) ? image_frames / 2 : entry;
	return(frame < image_frames ? std::optional<int>(frame) : std::nullopt);
}


inline bool AnimMiddleFrames::Contains(int frame, int image_frames) const
{
	return(Entries && std::any_of(Entries->begin(), Entries->end(), [&](int entry) {
		return(Resolve_Entry(entry, image_frames) == frame);
	}));
}


/// <summary>
/// Returns the frame numbers the list names with this image, in ascending order and each once.
/// </summary>
inline std::vector<int> AnimMiddleFrames::Resolve(int image_frames) const
{
	std::vector<int> frames;
	if (Entries) {
		for (int entry : *Entries) {
			if (std::optional<int> const frame = Resolve_Entry(entry, image_frames)) {
				frames.push_back(*frame);
			}
		}
	}
	std::sort(frames.begin(), frames.end());
	frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
	return(frames);
}


/// <summary>
/// Returns the entries that name no frame of a loaded image because it has too few frames.
/// </summary>
inline std::vector<int> AnimMiddleFrames::Beyond_Image(int image_frames) const
{
	std::vector<int> beyond;
	if (Entries && image_frames > 0) {
		std::copy_if(Entries->begin(), Entries->end(), std::back_inserter(beyond), [&](int entry) {
			return(entry >= image_frames);
		});
	}
	return(beyond);
}


inline void AnimMiddleFrames::Compute_CRC(CRCEngine & crc, int image_frames) const
{
	crc(Is_Set());
	if (Entries) {
		crc((int)Entries->size());
		for (int entry : *Entries) {
			crc(entry);
		}
		std::vector<int> const frames = Resolve(image_frames);
		crc((int)frames.size());
		for (int frame : frames) {
			crc(frame);
		}
	}
}


/// <summary>
/// Records that the type has started, which it does once until Restart.
/// </summary>
/// <returns>Returns true when this was the first call and the list holds frame 0.</returns>
inline bool AnimMiddleProgress::Is_Start_Due(AnimMiddleFrames const & frames, int image_frames)
{
	if (IsStarted) {
		return(false);
	}
	IsStarted = true;
	return(frames.Contains(0, image_frames));
}


/// <summary>
/// Records the frame the animation is on.
/// </summary>
/// <returns>Returns true when the animation has just reached the frame and the list holds it. Frame
/// 0 never qualifies, because Is_Start_Due covers it.</returns>
inline bool AnimMiddleProgress::Is_Frame_Due(int frame, AnimMiddleFrames const & frames, int image_frames)
{
	if (frame == LastFrame) {
		return(false);
	}
	LastFrame = frame;
	return(frame != 0 && frames.Contains(frame, image_frames));
}


inline void AnimMiddleProgress::Compute_CRC(CRCEngine & crc) const
{
	crc(LastFrame);
	crc(IsStarted);
}
