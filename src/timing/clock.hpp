// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - monotonic time primitives.
//
// All timing in StreamPrelude is expressed in signed 64-bit nanoseconds taken from
// a monotonic clock. Wall-clock time is never used, so system clock changes,
// DST and NTP adjustments cannot affect the countdown.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace sp {

using Nanos = std::int64_t;

inline constexpr Nanos kNsPerMs = 1'000'000;
inline constexpr Nanos kNsPerSec = 1'000'000'000;

constexpr Nanos msToNs(std::int64_t ms) { return ms * kNsPerMs; }
constexpr Nanos secToNs(std::int64_t s) { return s * kNsPerSec; }
constexpr std::int64_t nsToMs(Nanos ns) { return ns / kNsPerMs; }

// Source of monotonic time. Implementations must never go backwards.
class IClock {
public:
	virtual ~IClock() = default;
	virtual Nanos now() const = 0;
};

// std::chrono::steady_clock based implementation (monotonic by definition).
class SteadyClock final : public IClock {
public:
	Nanos now() const override
	{
		using namespace std::chrono;
		return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
	}
};

// Deterministic clock driven by tests and simulations.
class ManualClock final : public IClock {
public:
	explicit ManualClock(Nanos start = 0) : now_(start) {}
	Nanos now() const override { return now_.load(std::memory_order_acquire); }
	void advance(Nanos delta) { now_.fetch_add(delta, std::memory_order_acq_rel); }
	void set(Nanos t) { now_.store(t, std::memory_order_release); }

private:
	std::atomic<Nanos> now_;
};

// Accumulates running time, excluding paused intervals.
//
// elapsed() is always computed from the reference timestamps rather than by
// accumulating per-frame deltas, so there is no cumulative drift regardless of
// how often (or how irregularly) it is sampled.
class Stopwatch {
public:
	void start(Nanos now)
	{
		accumulated_ = 0;
		segmentStart_ = now;
		running_ = true;
		started_ = true;
	}

	void pause(Nanos now)
	{
		if (!running_)
			return;
		accumulated_ += clampNonNegative(now - segmentStart_);
		running_ = false;
	}

	void resume(Nanos now)
	{
		if (running_ || !started_)
			return;
		segmentStart_ = now;
		running_ = true;
	}

	void reset()
	{
		accumulated_ = 0;
		segmentStart_ = 0;
		running_ = false;
		started_ = false;
	}

	Nanos elapsed(Nanos now) const
	{
		if (!started_)
			return 0;
		return running_ ? accumulated_ + clampNonNegative(now - segmentStart_) : accumulated_;
	}

	bool running() const { return running_; }
	bool started() const { return started_; }

private:
	static Nanos clampNonNegative(Nanos v) { return v < 0 ? 0 : v; }

	Nanos accumulated_ = 0;
	Nanos segmentStart_ = 0;
	bool running_ = false;
	bool started_ = false;
};

} // namespace sp
