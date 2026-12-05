// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - resolves how the intro video is played against the countdown.
#pragma once

#include <optional>

#include "core/settings.hpp"

namespace sp {

// Durations within this tolerance are considered identical (container rounding).
inline constexpr Nanos kDurationMatchTolerance = msToNs(100);

// Speed range supported by the OBS media source ("speed_percent": 1..200).
inline constexpr int kMinSpeedPercent = 1;
inline constexpr int kMaxSpeedPercent = 200;

struct PlaybackPlan {
	Nanos countdown = 0;        // effective countdown duration
	bool loopIntro = false;     // media source looping flag
	bool clearOnEnd = true;     // false keeps the last frame visible
	int speedPercent = 100;     // media source speed
	bool durationsMatch = true; // video and requested countdown match
	bool speedClamped = false;  // AdaptSpeed could not reach the exact ratio
};

// videoDuration <= 0 means "unknown" (not probed yet / no video): the requested
// countdown is used as-is and the video plays once.
PlaybackPlan resolvePlayback(Nanos requestedCountdown, Nanos videoDuration, DurationPolicy policy) noexcept;

// Media position the intro video should be at after `elapsed` of running time,
// or nullopt if the video has ended (and is not looping).
std::optional<Nanos> expectedMediaTime(Nanos elapsed, Nanos videoDuration, const PlaybackPlan &plan) noexcept;

} // namespace sp
