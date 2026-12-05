// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include <random>
#include <thread>
#include <vector>

#include "core/countdown_format.hpp"
#include "core/intro_controller.hpp"

using namespace sp;

namespace {

Profile makeProfile(Nanos countdown = secToNs(300))
{
	Profile p;
	p.name = "Test";
	p.countdown = countdown;
	p.transitions.toOvertimeDuration = msToNs(800);
	p.transitions.toLiveDuration = msToNs(1000);
	return p;
}

// Advances the clock in frame-sized steps, ticking the controller each frame.
void runFrames(ManualClock &clock, IntroController &c, Nanos total, Nanos frame)
{
	for (Nanos t = 0; t < total; t += frame) {
		clock.advance(frame);
		c.tick();
	}
}

} // namespace

TEST_CASE("controller: start without renderers runs immediately")
{
	ManualClock clock(secToNs(1000));
	IntroController c(clock);
	c.setProfile(makeProfile(), secToNs(300));
	const auto r = c.dispatch(Event::Start);
	CHECK(r.status == CommandStatus::Accepted);
	CHECK(c.state() == State::IntroRunning);
	const auto s = c.snapshot();
	CHECK_EQ(s.remaining, secToNs(300));
	CHECK_EQ(formatRemaining(s.remaining, CountdownFormat::MinutesSeconds), std::string("05:00"));
	CHECK_EQ(s.runId, 1u);
}

TEST_CASE("controller: waits for renderer preload confirmation")
{
	ManualClock clock;
	IntroController c(clock);
	c.setPreloadParticipantsProvider([] { return 2; });
	c.setProfile(makeProfile(), 0);
	c.dispatch(Event::Start);
	CHECK(c.state() == State::Preloading);
	const auto cue = c.snapshot().cueId;
	c.reportPreloadResult(cue, true);
	CHECK(c.state() == State::Preloading);
	c.reportPreloadResult(cue - 1, true); // stale report must be ignored
	CHECK(c.state() == State::Preloading);
	c.reportPreloadResult(cue, true);
	CHECK(c.state() == State::IntroRunning);
}

TEST_CASE("controller: preload failure is explicit")
{
	ManualClock clock;
	IntroController c(clock);
	c.setPreloadParticipantsProvider([] { return 1; });
	c.dispatch(Event::Start);
	c.reportPreloadResult(c.snapshot().cueId, false, "Error.IntroFileMissing", "C:/missing.mp4");
	const auto s = c.snapshot();
	CHECK(s.state == State::Error);
	CHECK_EQ(s.errorKey, std::string("Error.IntroFileMissing"));
	CHECK_EQ(s.errorDetail, std::string("C:/missing.mp4"));
	// Restart clears the error.
	c.setPreloadParticipantsProvider([] { return 0; });
	c.dispatch(Event::Start);
	CHECK(c.state() == State::IntroRunning);
	CHECK(c.snapshot().errorKey.empty());
}

TEST_CASE("controller: preload timeout proceeds with warning")
{
	ManualClock clock;
	IntroController c(clock);
	c.setPreloadParticipantsProvider([] { return 1; });
	c.setPreloadTimeout(secToNs(2));
	c.dispatch(Event::Start);
	clock.advance(secToNs(1));
	c.tick();
	CHECK(c.state() == State::Preloading);
	clock.advance(secToNs(1));
	c.tick();
	CHECK(c.state() == State::IntroRunning);
	CHECK_EQ(c.snapshot().warningKey, std::string("Warning.PreloadSlow"));
}

TEST_CASE("controller: acceptance - 300s intro, 120 overtime loops, go live, restart")
{
	ManualClock clock(secToNs(5));
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(300)), secToNs(300));

	std::vector<State> seen;
	const int id = c.addListener([&](const Snapshot &s, State) { seen.push_back(s.state); });

	CHECK(c.dispatch(Event::Start).status == CommandStatus::Accepted);
	// 60 fps for 299.5 s: still in the intro, countdown shows 00:01.
	runFrames(clock, c, msToNs(299'500), kNsPerSec / 60);
	auto s = c.snapshot();
	CHECK(s.state == State::IntroRunning);
	CHECK_EQ(formatRemaining(s.remaining, CountdownFormat::MinutesSeconds), std::string("00:01"));

	runFrames(clock, c, msToNs(600), kNsPerSec / 60);
	s = c.snapshot();
	CHECK(s.state == State::TransitionToOvertime || s.state == State::OvertimeRunning);
	CHECK(s.countdownExpired);
	CHECK_EQ(s.remaining, 0);

	// 120 loops of a 30 s overtime video at an unstable frame rate.
	std::mt19937 rng(42);
	std::uniform_int_distribution<Nanos> jitter(msToNs(4), msToNs(40));
	const Nanos overtimeTarget = secToNs(30) * 120;
	while (c.snapshot().overtimeElapsed < overtimeTarget) {
		clock.advance(jitter(rng));
		c.tick();
	}
	s = c.snapshot();
	CHECK(s.state == State::OvertimeRunning);
	// No cumulative drift: overtime elapsed equals total elapsed minus countdown.
	CHECK_EQ(s.overtimeElapsed, s.elapsed - secToNs(300));
	CHECK(s.overtimeElapsed - overtimeTarget < msToNs(41));

	CHECK(c.dispatch(Event::GoLive).status == CommandStatus::Accepted);
	CHECK(c.state() == State::TransitionToLive);
	CHECK(c.dispatch(Event::GoLive).status == CommandStatus::Ignored); // double press
	c.reportLiveTransitionResult(true);
	CHECK(c.state() == State::Completed);

	// Restart: everything starts again from zero.
	CHECK(c.dispatch(Event::Start).status == CommandStatus::Accepted);
	s = c.snapshot();
	CHECK(s.state == State::IntroRunning);
	CHECK_EQ(s.remaining, secToNs(300));
	CHECK_EQ(s.overtimeElapsed, 0);
	CHECK(!s.countdownExpired);
	CHECK_EQ(s.runId, 2u);

	c.removeListener(id);
	CHECK(!seen.empty());
}

TEST_CASE("controller: countdown is frame-rate independent")
{
	for (int fps : {24, 30, 60, 120, 144}) {
		ManualClock clock;
		IntroController c(clock);
		c.setProfile(makeProfile(secToNs(10)), 0);
		c.dispatch(Event::Start);
		runFrames(clock, c, secToNs(7), kNsPerSec / fps);
		const auto s = c.snapshot();
		// Remaining is computed from the reference timestamp: exact.
		CHECK_EQ(s.remaining, secToNs(10) - s.elapsed);
		CHECK(s.elapsed >= secToNs(7) && s.elapsed < secToNs(7) + kNsPerSec / fps);
	}
}

TEST_CASE("controller: overtime starts at the exact boundary despite late tick")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(10)), 0);
	c.dispatch(Event::Start);
	// A 3 s stall (e.g. dropped frames) crosses the boundary.
	clock.advance(secToNs(13));
	c.tick();
	const auto s = c.snapshot();
	CHECK(s.state == State::OvertimeRunning); // both boundaries crossed in one tick
	CHECK_EQ(s.overtimeElapsed, secToNs(3));
}

TEST_CASE("controller: pause excludes paused time")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(60)), 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(10));
	CHECK(c.dispatch(Event::Pause).status == CommandStatus::Accepted);
	CHECK(c.dispatch(Event::Pause).status == CommandStatus::Ignored);
	clock.advance(secToNs(100)); // long pause
	c.tick();
	CHECK(c.state() == State::IntroPaused);
	CHECK_EQ(c.snapshot().remaining, secToNs(50));
	CHECK(c.dispatch(Event::Resume).status == CommandStatus::Accepted);
	clock.advance(secToNs(5));
	CHECK_EQ(c.snapshot().remaining, secToNs(45));
}

TEST_CASE("controller: skip to overtime and reset")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(60)), 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(20));
	CHECK(c.dispatch(Event::SkipToOvertime).status == CommandStatus::Accepted);
	auto s = c.snapshot();
	CHECK(s.state == State::TransitionToOvertime);
	CHECK(!s.countdownExpired);
	CHECK(c.dispatch(Event::SkipToOvertime).status == CommandStatus::Ignored);
	clock.advance(secToNs(5));
	c.tick();
	s = c.snapshot();
	CHECK(s.state == State::OvertimeRunning);
	CHECK_EQ(s.overtimeElapsed, secToNs(5));

	const auto cue = s.cueId;
	CHECK(c.dispatch(Event::Reset).status == CommandStatus::Accepted);
	s = c.snapshot();
	CHECK(s.state == State::Ready);
	CHECK(s.cueId > cue);
	CHECK_EQ(s.remaining, secToNs(60));
	CHECK(!s.inOvertimePhase);
}

TEST_CASE("controller: go live from ready (skip intro entirely)")
{
	ManualClock clock;
	IntroController c(clock);
	c.setPreloadParticipantsProvider([] { return 0; });
	c.dispatch(Event::Preload);
	CHECK(c.state() == State::Ready);
	CHECK(c.dispatch(Event::GoLive).status == CommandStatus::Accepted);
	CHECK(c.state() == State::TransitionToLive);
}

TEST_CASE("controller: failed live transition falls back to overtime")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(10)), 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(3));
	c.dispatch(Event::GoLive);
	c.reportLiveTransitionResult(false, "Warning.DestinationSceneMissing", "Gameplay");
	const auto s = c.snapshot();
	CHECK(s.state == State::OvertimeRunning);
	CHECK(s.inOvertimePhase);
	CHECK_EQ(s.warningKey, std::string("Warning.DestinationSceneMissing"));
	CHECK(c.dispatch(Event::GoLive).status == CommandStatus::Accepted);
}

TEST_CASE("controller: live transition timeout completes")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = makeProfile(secToNs(10));
	c.setProfile(p, 0);
	c.setLiveTransitionTimeout(secToNs(2));
	c.dispatch(Event::Start);
	c.dispatch(Event::GoLive);
	clock.advance(p.transitions.toLiveDuration + secToNs(2));
	c.tick();
	CHECK(c.state() == State::Completed);
}

TEST_CASE("controller: auto go-live is opt-in")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = makeProfile(secToNs(5));
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	runFrames(clock, c, secToNs(600), msToNs(50));
	CHECK(c.state() == State::OvertimeRunning); // default: never leaves overtime by itself

	p.triggers.autoGoLiveAfterOvertime = true;
	p.triggers.autoGoLiveDelay = secToNs(10);
	c.dispatch(Event::Stop);
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	runFrames(clock, c, secToNs(14), msToNs(50));
	CHECK(c.state() == State::OvertimeRunning);
	runFrames(clock, c, secToNs(2), msToNs(50));
	CHECK(c.state() == State::TransitionToLive);
}

TEST_CASE("controller: profile change during intro is deferred")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(60)), 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(10));
	CHECK(!c.setProfile(makeProfile(secToNs(120)), 0));
	auto s = c.snapshot();
	CHECK(s.profileChangePending);
	CHECK_EQ(s.countdownTotal, secToNs(60));
	CHECK_EQ(s.remaining, secToNs(50));
	c.dispatch(Event::Reset);
	s = c.snapshot();
	CHECK(!s.profileChangePending);
	CHECK_EQ(s.countdownTotal, secToNs(120));
}

TEST_CASE("controller: duration policy match video adjusts the countdown")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = makeProfile(secToNs(300));
	p.durationPolicy = DurationPolicy::MatchVideoDuration;
	c.setProfile(p, secToNs(245));
	c.dispatch(Event::Start);
	CHECK_EQ(c.snapshot().countdownTotal, secToNs(245));
}

TEST_CASE("controller: rejected and repeated commands")
{
	ManualClock clock;
	IntroController c(clock);
	CHECK(c.dispatch(Event::Pause).status == CommandStatus::Rejected);
	CHECK(c.dispatch(Event::GoLive).status == CommandStatus::Rejected);
	CHECK(c.dispatch(Event::Stop).status == CommandStatus::Ignored);
	CHECK(c.dispatch(Event::CountdownExpired).status == CommandStatus::Rejected); // not a command
	c.dispatch(Event::Start);
	CHECK(c.dispatch(Event::Start).status == CommandStatus::Ignored);
	CHECK(c.state() == State::IntroRunning);
}

TEST_CASE("controller: fault from any active state lands in error")
{
	ManualClock clock;
	IntroController c(clock);
	c.dispatch(Event::Start);
	c.reportFault("Error.Decode", "overtime.mp4");
	CHECK(c.state() == State::Error);
	CHECK(c.dispatch(Event::Reset).status == CommandStatus::Accepted);
	CHECK(c.state() == State::Idle);
}

TEST_CASE("controller: listeners may re-enter the controller")
{
	ManualClock clock;
	IntroController c(clock);
	std::vector<State> order;
	c.addListener([&](const Snapshot &s, State) {
		order.push_back(s.state);
		if (s.state == State::IntroRunning)
			c.dispatch(Event::Pause); // re-entrant command
	});
	c.dispatch(Event::Start);
	CHECK(c.state() == State::IntroPaused);
	CHECK(order.size() >= 4);
	CHECK(order.back() == State::IntroPaused);
}

TEST_CASE("controller: concurrent commands keep a consistent state")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(makeProfile(secToNs(2)), 0);
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; ++t) {
		threads.emplace_back([&, t] {
			for (int i = 0; i < 2000; ++i) {
				switch ((i + t) % 7) {
				case 0: c.dispatch(Event::Start); break;
				case 1: c.dispatch(Event::Pause); break;
				case 2: c.dispatch(Event::Resume); break;
				case 3: c.dispatch(Event::SkipToOvertime); break;
				case 4: c.dispatch(Event::GoLive); break;
				case 5: c.reportLiveTransitionResult(true); break;
				default: clock.advance(msToNs(7)); c.tick(); break;
				}
				(void)c.snapshot();
			}
		});
	}
	for (auto &th : threads)
		th.join();
	const auto s = c.snapshot();
	CHECK(s.remaining >= 0);
	CHECK(s.overtimeElapsed >= 0);
	CHECK(c.dispatch(Event::Stop).status != CommandStatus::Rejected);
	CHECK(c.state() == State::Idle);
}
