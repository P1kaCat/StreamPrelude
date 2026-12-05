// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - the intro controller.
//
// Owns the state machine, the countdown stopwatch and the active profile
// snapshot. It is the single source of truth: renderers (OBS sources), the
// dock, hotkeys and obs-websocket all observe snapshots and send commands.
//
// Thread-safety: every public member may be called from any thread.
// Listeners are invoked outside the internal lock, in order, on the thread that
// caused the change; a listener may call back into the controller.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/settings.hpp"
#include "core/state_machine.hpp"
#include "media/playback_plan.hpp"
#include "timing/clock.hpp"

namespace sp {

enum class CommandStatus {
	Accepted, // state changed (or a side effect was applied)
	Ignored,  // already in the requested situation (e.g. Pause while paused)
	Rejected, // not valid in the current state
};

struct CommandResult {
	CommandStatus status = CommandStatus::Rejected;
	State state = State::Idle;
};

struct Snapshot {
	State state = State::Idle;
	std::uint64_t runId = 0;    // increments every time an intro starts from zero
	std::uint64_t cueId = 0;    // increments every time media must be (re)cued
	std::uint64_t revision = 0; // increments on every state change
	Nanos now = 0;

	Nanos countdownTotal = 0;
	Nanos remaining = 0;
	Nanos elapsed = 0;         // running time since start (pauses excluded)
	Nanos overtimeElapsed = 0; // running time since overtime began
	double introProgress = 0.0;
	double overtimeTransition = 0.0; // 0..1 (1 once in overtime)
	bool countdownExpired = false;
	bool inOvertimePhase = false; // overtime layer visible
	bool introPhase = false;      // intro layer visible

	bool goingLive = false;
	Nanos sinceLiveStart = 0;

	PlaybackPlan playback{};
	Profile profile{};
	bool profileChangePending = false;

	std::string errorKey; // locale key, e.g. "Error.IntroFileMissing"
	std::string errorDetail;
	std::string warningKey; // non-fatal (e.g. destination scene missing)
	std::string warningDetail;
};

class IntroController {
public:
	using Listener = std::function<void(const Snapshot &snapshot, State previous)>;

	explicit IntroController(const IClock &clock);
	IntroController(const IntroController &) = delete;
	IntroController &operator=(const IntroController &) = delete;

	// Applies a profile. While an intro is active the change is deferred until
	// the next Preload/Start/Reset so a running intro is never disrupted.
	// Returns true if applied immediately.
	bool setProfile(const Profile &profile, Nanos introVideoDuration);

	// Number of renderers that must confirm preloading (provided by the host).
	void setPreloadParticipantsProvider(std::function<int()> provider);
	void setPreloadTimeout(Nanos timeout);
	void setLiveTransitionTimeout(Nanos extra);

	CommandResult dispatch(Event command);

	// Renderer feedback. `cueId` guards against stale reports.
	void reportPreloadResult(std::uint64_t cueId, bool ok, const std::string &errorKey = {},
				 const std::string &detail = {});
	void reportLiveTransitionResult(bool ok, const std::string &warningKey = {}, const std::string &detail = {});
	void reportFault(const std::string &errorKey, const std::string &detail = {});
	void clearWarning();

	// Advances time-driven transitions. Call regularly (once per video frame).
	void tick();

	Snapshot snapshot() const;
	State state() const;

	int addListener(Listener listener);
	void removeListener(int id);

private:
	struct Pending {
		Snapshot snapshot;
		State previous;
	};

	// All *Locked helpers require mutex_ held.
	bool applyEventLocked(Event ev, Nanos now);
	void onEnterLocked(State from, State to, Event ev, Nanos now);
	void tickLocked(Nanos now);
	Snapshot snapshotLocked(Nanos now) const;
	void applyPendingProfileLocked();
	void deliver(std::unique_lock<std::mutex> &lock);

	const IClock &clock_;
	mutable std::mutex mutex_;

	State state_ = State::Idle;
	std::uint64_t runId_ = 0;
	std::uint64_t cueId_ = 0;
	std::uint64_t revision_ = 0;

	Profile profile_{};
	Nanos introVideoDuration_ = 0;
	PlaybackPlan playback_{};
	bool hasPendingProfile_ = false;
	Profile pendingProfile_{};
	Nanos pendingVideoDuration_ = 0;

	Stopwatch stopwatch_;
	Nanos overtimeStart_ = 0; // stopwatch time at which overtime began
	bool countdownExpired_ = false;
	bool overtimeBegan_ = false;
	bool autoStart_ = false;

	Nanos preloadStart_ = 0;
	Nanos preloadTimeout_ = secToNs(8);
	int preloadExpected_ = 0;
	int preloadOk_ = 0;
	std::function<int()> participantsProvider_;

	Nanos liveStart_ = 0;
	Nanos liveTimeoutExtra_ = secToNs(3);

	std::string errorKey_, errorDetail_, warningKey_, warningDetail_;

	std::vector<std::pair<int, std::shared_ptr<Listener>>> listeners_;
	int nextListenerId_ = 1;
	std::deque<Pending> pending_;
	bool delivering_ = false;
};

} // namespace sp
