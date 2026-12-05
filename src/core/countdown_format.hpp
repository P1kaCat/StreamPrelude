// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - countdown / overtime text formatting.
#pragma once

#include <string>

#include "core/settings.hpp"

namespace sp {

// Localized unit labels for the Verbose format, supplied by the UI layer.
struct UnitLabels {
	std::string hours = "h";
	std::string minutes = "min";
	std::string seconds = "s";
};

// Seconds displayed for a remaining duration. Rounds up so that a 5:00
// countdown shows 05:00 at start and reaches 00:00 exactly at expiry.
std::int64_t displaySecondsRemaining(Nanos remaining) noexcept;

// Seconds displayed for elapsed overtime (rounds down).
std::int64_t displaySecondsElapsed(Nanos elapsed) noexcept;

std::string formatSeconds(std::int64_t totalSeconds, CountdownFormat format, const UnitLabels &units = {});

inline std::string formatRemaining(Nanos remaining, CountdownFormat format, const UnitLabels &units = {})
{
	return formatSeconds(displaySecondsRemaining(remaining), format, units);
}

// "+MM:SS" style string for overtime.
std::string formatOvertime(Nanos elapsed, CountdownFormat format, const UnitLabels &units = {});

// "Starting soon" + 0..3 dots, cycling every 500 ms.
std::string waitingAnimationText(const std::string &base, Nanos t);

} // namespace sp
