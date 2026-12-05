// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/countdown_format.hpp"

#include <cstdio>

namespace sp {

std::int64_t displaySecondsRemaining(Nanos remaining) noexcept
{
	if (remaining <= 0)
		return 0;
	return (remaining + kNsPerSec - 1) / kNsPerSec;
}

std::int64_t displaySecondsElapsed(Nanos elapsed) noexcept
{
	return elapsed <= 0 ? 0 : elapsed / kNsPerSec;
}

std::string formatSeconds(std::int64_t total, CountdownFormat format, const UnitLabels &units)
{
	if (total < 0)
		total = 0;
	const long long h = total / 3600;
	const long long m = (total % 3600) / 60;
	const long long s = total % 60;
	char buf[96];

	switch (format) {
	case CountdownFormat::MinutesSeconds:
		std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(total / 60), s);
		return buf;
	case CountdownFormat::HoursMinutesSeconds:
		std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", h, m, s);
		return buf;
	case CountdownFormat::SecondsOnly:
		std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(total));
		return buf;
	case CountdownFormat::Verbose: {
		std::string out;
		if (h > 0) {
			std::snprintf(buf, sizeof(buf), "%lld %s ", h, units.hours.c_str());
			out += buf;
		}
		if (h > 0 || m > 0) {
			std::snprintf(buf, sizeof(buf), "%lld %s ", m, units.minutes.c_str());
			out += buf;
		}
		std::snprintf(buf, sizeof(buf), "%02lld %s", s, units.seconds.c_str());
		out += buf;
		return out;
	}
	}
	return {};
}

std::string formatOvertime(Nanos elapsed, CountdownFormat format, const UnitLabels &units)
{
	return "+" + formatSeconds(displaySecondsElapsed(elapsed), format, units);
}

std::string waitingAnimationText(const std::string &base, Nanos t)
{
	const auto dots = static_cast<std::size_t>((t < 0 ? 0 : t) / msToNs(500) % 4);
	return base + std::string(dots, '.');
}

} // namespace sp
