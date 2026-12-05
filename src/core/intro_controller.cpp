// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/intro_controller.hpp"

#include <algorithm>

#include "transitions/curves.hpp"

namespace sp {

IntroController::IntroController(const IClock &clock) : clock_(clock)
{
	playback_ = resolvePlayback(profile_.countdown, 0, profile_.durationPolicy);
}

bool IntroController::setProfile(const Profile &profile, Nanos introVideoDuration)
{
	std::unique_lock lock(mutex_);
	const bool busy = isActive(state_) || state_ == State::Preloading;
	if (busy) {
		pendingProfile_ = profile;
		pendingVideoDuration_ = introVideoDuration;
		hasPendingProfile_ = true;
		++revision_;
		pending_.push_back({snapshotLocked(clock_.now()), state_});
		deliver(lock);
		return false;
	}
	profile_ = profile;
	introVideoDuration_ = introVideoDuration;
	hasPendingProfile_ = false;
	playback_ = resolvePlayback(profile_.countdown, introVideoDuration_, profile_.durationPolicy);
	++revision_;
	pending_.push_back({snapshotLocked(clock_.now()), state_});
	deliver(lock);
	return true;
}

void IntroController::setPreloadParticipantsProvider(std::function<int()> provider)
{
	std::lock_guard lock(mutex_);
	participantsProvider_ = std::move(provider);
}

void IntroController::setPreloadTimeout(Nanos timeout)
{
	std::lock_guard lock(mutex_);
	preloadTimeout_ = std::max<Nanos>(timeout, 0);
}

void IntroController::setLiveTransitionTimeout(Nanos extra)
{
	std::lock_guard lock(mutex_);
	liveTimeoutExtra_ = std::max<Nanos>(extra, 0);
}

void IntroController::applyPendingProfileLocked()
{
	if (!hasPendingProfile_)
		return;
	profile_ = pendingProfile_;
	introVideoDuration_ = pendingVideoDuration_;
	hasPendingProfile_ = false;
	playback_ = resolvePlayback(profile_.countdown, introVideoDuration_, profile_.durationPolicy);
}

CommandResult IntroController::dispatch(Event command)
{
	std::unique_lock lock(mutex_);
	if (!isCommand(command))
		return {CommandStatus::Rejected, state_};

	const Nanos now = clock_.now();
	tickLocked(now); // bring time-driven state up to date first

	// Idempotent repeats are reported as Ignored rather than Rejected.
	const bool repeat = (command == Event::Pause && state_ == State::IntroPaused) ||
			    (command == Event::Resume && state_ == State::IntroRunning) ||
			    (command == Event::Start && (state_ == State::IntroRunning || state_ == State::Preloading)) ||
			    (command == Event::GoLive && state_ == State::TransitionToLive) ||
			    (command == Event::SkipToOvertime &&
			     (state_ == State::TransitionToOvertime || state_ == State::OvertimeRunning)) ||
			    (command == Event::Stop && state_ == State::Idle) ||
			    (command == Event::Reset && state_ == State::Idle);
	if (repeat) {
		if (command == Event::Start && state_ == State::Preloading)
			autoStart_ = true;
		return {CommandStatus::Ignored, state_};
	}

	if (command == Event::Start && (state_ == State::Idle || state_ == State::Completed || state_ == State::Error))
		autoStart_ = true;
	else if (command == Event::Preload || command == Event::Stop || command == Event::Reset)
		autoStart_ = false;

	const bool ok = applyEventLocked(command, now);
	if (ok)
		tickLocked(now); // e.g. preload with no participants completes at once
	const State s = state_;
	deliver(lock);
	return {ok ? CommandStatus::Accepted : CommandStatus::Rejected, s};
}

bool IntroController::applyEventLocked(Event ev, Nanos now)
{
	const auto next = nextState(state_, ev);
	if (!next)
		return false;
	const State from = state_;
	state_ = *next;
	++revision_;
	onEnterLocked(from, state_, ev, now);
	pending_.push_back({snapshotLocked(now), from});
	return true;
}

void IntroController::onEnterLocked(State from, State to, Event ev, Nanos now)
{
	switch (to) {
	case State::Idle:
		stopwatch_.reset();
		countdownExpired_ = false;
		overtimeBegan_ = false;
		autoStart_ = false;
		errorKey_.clear();
		errorDetail_.clear();
		applyPendingProfileLocked();
		++cueId_;
		break;
	case State::Preloading:
		applyPendingProfileLocked();
		stopwatch_.reset();
		countdownExpired_ = false;
		overtimeBegan_ = false;
		errorKey_.clear();
		errorDetail_.clear();
		warningKey_.clear();
		warningDetail_.clear();
		++cueId_;
		preloadStart_ = now;
		preloadOk_ = 0;
		preloadExpected_ = participantsProvider_ ? std::max(0, participantsProvider_()) : 0;
		break;
	case State::Ready:
		if (ev == Event::Reset) {
			applyPendingProfileLocked();
			stopwatch_.reset();
			countdownExpired_ = false;
			overtimeBegan_ = false;
			++cueId_; // renderers seek back to zero
		}
		break;
	case State::IntroRunning:
		if (from == State::Ready) {
			++runId_;
			stopwatch_.start(now);
			countdownExpired_ = false;
			overtimeBegan_ = false;
			overtimeStart_ = 0;
		} else if (from == State::IntroPaused) {
			stopwatch_.resume(now);
		}
		break;
	case State::IntroPaused:
		stopwatch_.pause(now);
		break;
	case State::TransitionToOvertime:
		if (!stopwatch_.started()) {
			// Skip straight from Ready: overtime starts now.
			++runId_;
			stopwatch_.start(now);
		} else if (!stopwatch_.running()) {
			stopwatch_.resume(now);
		}
		overtimeBegan_ = true;
		if (ev == Event::CountdownExpired) {
			// Overtime begins exactly at the countdown boundary, not at the
			// (slightly later) tick that detected it: no cumulative lag.
			overtimeStart_ = playback_.countdown;
			countdownExpired_ = true;
		} else {
			overtimeStart_ = stopwatch_.elapsed(now);
		}
		break;
	case State::OvertimeRunning:
		break;
	case State::TransitionToLive:
		if (stopwatch_.started() && !stopwatch_.running())
			stopwatch_.resume(now);
		liveStart_ = now;
		break;
	case State::Completed:
		stopwatch_.pause(now);
		autoStart_ = false;
		break;
	case State::Error:
		stopwatch_.pause(now);
		autoStart_ = false;
		break;
	}
}

void IntroController::tick()
{
	std::unique_lock lock(mutex_);
	tickLocked(clock_.now());
	deliver(lock);
}

void IntroController::tickLocked(Nanos now)
{
	// Loop because one tick may cross several boundaries (e.g. after a long
	// stall: countdown expiry and the overtime transition end).
	for (int guard = 0; guard < 8; ++guard) {
		switch (state_) {
		case State::Preloading: {
			if (preloadOk_ >= preloadExpected_ || now - preloadStart_ >= preloadTimeout_) {
				if (preloadOk_ < preloadExpected_) {
					warningKey_ = "Warning.PreloadSlow";
					warningDetail_.clear();
				}
				applyEventLocked(Event::PreloadSucceeded, now);
				if (autoStart_) {
					autoStart_ = false;
					applyEventLocked(Event::Start, now);
				}
				continue;
			}
			return;
		}
		case State::IntroRunning:
			if (stopwatch_.elapsed(now) >= playback_.countdown) {
				applyEventLocked(Event::CountdownExpired, now);
				continue;
			}
			return;
		case State::TransitionToOvertime:
			if (stopwatch_.elapsed(now) - overtimeStart_ >= profile_.transitions.toOvertimeDuration) {
				applyEventLocked(Event::OvertimeTransitionDone, now);
				continue;
			}
			return;
		case State::OvertimeRunning:
			if (profile_.triggers.autoGoLiveAfterOvertime &&
			    stopwatch_.elapsed(now) - overtimeStart_ >= profile_.triggers.autoGoLiveDelay) {
				applyEventLocked(Event::GoLive, now);
				continue;
			}
			return;
		case State::TransitionToLive:
			if (now - liveStart_ >= profile_.transitions.toLiveDuration + liveTimeoutExtra_) {
				applyEventLocked(Event::LiveTransitionDone, now);
				continue;
			}
			return;
		default:
			return;
		}
	}
}

void IntroController::reportPreloadResult(std::uint64_t cueId, bool ok, const std::string &errorKey,
					  const std::string &detail)
{
	std::unique_lock lock(mutex_);
	if (state_ != State::Preloading || cueId != cueId_)
		return;
	const Nanos now = clock_.now();
	if (!ok) {
		errorKey_ = errorKey.empty() ? "Error.Preload" : errorKey;
		errorDetail_ = detail;
		autoStart_ = false;
		applyEventLocked(Event::PreloadFailed, now);
	} else {
		++preloadOk_;
		tickLocked(now);
	}
	deliver(lock);
}

void IntroController::reportLiveTransitionResult(bool ok, const std::string &warningKey, const std::string &detail)
{
	std::unique_lock lock(mutex_);
	if (state_ != State::TransitionToLive)
		return;
	const Nanos now = clock_.now();
	if (ok) {
		applyEventLocked(Event::LiveTransitionDone, now);
	} else {
		// The scene switch failed (e.g. destination deleted). Never leave the
		// viewer on a black screen: return to overtime and surface a warning.
		warningKey_ = warningKey.empty() ? "Warning.LiveTransitionFailed" : warningKey;
		warningDetail_ = detail;
		const State from = state_;
		state_ = State::OvertimeRunning;
		++revision_;
		if (!overtimeBegan_) {
			if (!stopwatch_.started())
				stopwatch_.start(now);
			overtimeStart_ = stopwatch_.elapsed(now);
			overtimeBegan_ = true;
		}
		pending_.push_back({snapshotLocked(now), from});
	}
	deliver(lock);
}

void IntroController::reportFault(const std::string &errorKey, const std::string &detail)
{
	std::unique_lock lock(mutex_);
	if (state_ == State::Idle || state_ == State::Error)
		return;
	errorKey_ = errorKey;
	errorDetail_ = detail;
	applyEventLocked(Event::Fault, clock_.now());
	deliver(lock);
}

void IntroController::clearWarning()
{
	std::unique_lock lock(mutex_);
	if (warningKey_.empty())
		return;
	warningKey_.clear();
	warningDetail_.clear();
	++revision_;
	pending_.push_back({snapshotLocked(clock_.now()), state_});
	deliver(lock);
}

Snapshot IntroController::snapshot() const
{
	std::lock_guard lock(mutex_);
	return snapshotLocked(clock_.now());
}

State IntroController::state() const
{
	std::lock_guard lock(mutex_);
	return state_;
}

Snapshot IntroController::snapshotLocked(Nanos now) const
{
	Snapshot s;
	s.state = state_;
	s.runId = runId_;
	s.cueId = cueId_;
	s.revision = revision_;
	s.now = now;
	s.countdownTotal = playback_.countdown;
	s.playback = playback_;
	s.profile = profile_;
	s.profileChangePending = hasPendingProfile_;

	const Nanos elapsed = stopwatch_.elapsed(now);
	s.elapsed = elapsed;
	s.remaining = std::max<Nanos>(0, playback_.countdown - elapsed);
	s.countdownExpired = countdownExpired_ || (stopwatch_.started() && elapsed >= playback_.countdown);
	s.introProgress = playback_.countdown > 0 ? clamp01(static_cast<double>(elapsed) / playback_.countdown) : 1.0;

	const bool overtimeStarted = overtimeBegan_ && state_ != State::Idle && state_ != State::Ready &&
				     state_ != State::Preloading;
	if (overtimeStarted) {
		s.overtimeElapsed = std::max<Nanos>(0, elapsed - overtimeStart_);
		s.overtimeTransition = state_ == State::TransitionToOvertime
					       ? progress(s.overtimeElapsed, profile_.transitions.toOvertimeDuration)
					       : 1.0;
	}
	s.inOvertimePhase = overtimeStarted;
	s.introPhase = state_ == State::Ready || state_ == State::IntroRunning || state_ == State::IntroPaused ||
		       (state_ == State::TransitionToOvertime && s.overtimeTransition < 1.0) ||
		       (state_ == State::TransitionToLive && !overtimeStarted);

	s.goingLive = state_ == State::TransitionToLive;
	s.sinceLiveStart = s.goingLive ? now - liveStart_ : 0;

	s.errorKey = errorKey_;
	s.errorDetail = errorDetail_;
	s.warningKey = warningKey_;
	s.warningDetail = warningDetail_;
	return s;
}

int IntroController::addListener(Listener listener)
{
	std::lock_guard lock(mutex_);
	const int id = nextListenerId_++;
	listeners_.emplace_back(id, std::make_shared<Listener>(std::move(listener)));
	return id;
}

void IntroController::removeListener(int id)
{
	std::lock_guard lock(mutex_);
	listeners_.erase(std::remove_if(listeners_.begin(), listeners_.end(),
					[id](const auto &p) { return p.first == id; }),
			 listeners_.end());
}

void IntroController::deliver(std::unique_lock<std::mutex> &lock)
{
	// Only one thread drains at a time; re-entrant changes made by listeners
	// are queued and delivered by the outer loop, preserving order.
	if (delivering_)
		return;
	delivering_ = true;
	while (!pending_.empty()) {
		Pending p = std::move(pending_.front());
		pending_.pop_front();
		std::vector<std::shared_ptr<Listener>> targets;
		targets.reserve(listeners_.size());
		for (auto &l : listeners_)
			targets.push_back(l.second);
		lock.unlock();
		for (auto &t : targets)
			(*t)(p.snapshot, p.previous);
		lock.lock();
	}
	delivering_ = false;
}

} // namespace sp
