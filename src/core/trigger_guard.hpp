// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - suppresses duplicate automation triggers.
//
// Several automation sources can fire for the same user action (e.g. starting
// the stream also activates the intro scene). The guard lets the first one
// through and drops any other trigger within the cooldown window.
#pragma once

#include <mutex>

#include "timing/clock.hpp"

namespace sp {

class TriggerGuard {
public:
	explicit TriggerGuard(Nanos cooldown = secToNs(2)) : cooldown_(cooldown) {}

	// Returns true if the trigger may proceed.
	bool tryFire(Nanos now)
	{
		std::lock_guard lock(mutex_);
		if (fired_ && now - last_ < cooldown_)
			return false;
		fired_ = true;
		last_ = now;
		return true;
	}

	void reset()
	{
		std::lock_guard lock(mutex_);
		fired_ = false;
	}

private:
	std::mutex mutex_;
	Nanos cooldown_;
	Nanos last_ = 0;
	bool fired_ = false;
};

} // namespace sp
