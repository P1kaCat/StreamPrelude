// SPDX-License-Identifier: GPL-2.0-or-later
#include "media/playback_plan.hpp"

#include <algorithm>
#include <cmath>

namespace sp {

PlaybackPlan resolvePlayback(Nanos requestedCountdown, Nanos videoDuration, DurationPolicy policy) noexcept
{
	PlaybackPlan plan;
	plan.countdown = std::max<Nanos>(requestedCountdown, 0);

	if (videoDuration <= 0)
		return plan;

	const Nanos diff = videoDuration > requestedCountdown ? videoDuration - requestedCountdown
							       : requestedCountdown - videoDuration;
	plan.durationsMatch = diff <= kDurationMatchTolerance;
	if (plan.durationsMatch)
		return plan;

	switch (policy) {
	case DurationPolicy::StopAtEnd:
		break;
	case DurationPolicy::LoopVideo:
		plan.loopIntro = true;
		break;
	case DurationPolicy::FreezeLastFrame:
		plan.clearOnEnd = false;
		break;
	case DurationPolicy::MatchVideoDuration:
		plan.countdown = videoDuration;
		plan.clearOnEnd = false;
		break;
	case DurationPolicy::AdaptSpeed: {
		if (requestedCountdown <= 0)
			break;
		const double ratio = static_cast<double>(videoDuration) / static_cast<double>(requestedCountdown);
		const long exact = std::lround(ratio * 100.0);
		const long clamped = std::clamp<long>(exact, kMinSpeedPercent, kMaxSpeedPercent);
		plan.speedPercent = static_cast<int>(clamped);
		plan.speedClamped = clamped != exact;
		plan.clearOnEnd = false;
		break;
	}
	}
	return plan;
}

std::optional<Nanos> expectedMediaTime(Nanos elapsed, Nanos videoDuration, const PlaybackPlan &plan) noexcept
{
	if (elapsed < 0)
		elapsed = 0;
	// Media position advances at speedPercent/100 of wall time.
	const Nanos scaled = static_cast<Nanos>((static_cast<long double>(elapsed) * plan.speedPercent) / 100.0L);
	if (videoDuration <= 0)
		return scaled;
	if (plan.loopIntro)
		return scaled % videoDuration;
	if (scaled >= videoDuration)
		return std::nullopt;
	return scaled;
}

} // namespace sp
