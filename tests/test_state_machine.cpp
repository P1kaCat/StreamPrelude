// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include "core/state_machine.hpp"

using namespace sp;

namespace {
constexpr State kAllStates[] = {State::Idle,
				State::Preloading,
				State::Ready,
				State::IntroRunning,
				State::IntroPaused,
				State::TransitionToOvertime,
				State::OvertimeRunning,
				State::TransitionToLive,
				State::Completed,
				State::Error};
} // namespace

TEST_CASE("state machine: nominal path")
{
	CHECK(nextState(State::Idle, Event::Start) == State::Preloading);
	CHECK(nextState(State::Preloading, Event::PreloadSucceeded) == State::Ready);
	CHECK(nextState(State::Ready, Event::Start) == State::IntroRunning);
	CHECK(nextState(State::IntroRunning, Event::CountdownExpired) == State::TransitionToOvertime);
	CHECK(nextState(State::TransitionToOvertime, Event::OvertimeTransitionDone) == State::OvertimeRunning);
	CHECK(nextState(State::OvertimeRunning, Event::GoLive) == State::TransitionToLive);
	CHECK(nextState(State::TransitionToLive, Event::LiveTransitionDone) == State::Completed);
	CHECK(nextState(State::Completed, Event::Start) == State::Preloading);
}

TEST_CASE("state machine: pause only from running intro")
{
	for (State s : kAllStates) {
		const auto n = nextState(s, Event::Pause);
		if (s == State::IntroRunning)
			CHECK(n == State::IntroPaused);
		else
			CHECK(!n.has_value());
	}
	CHECK(nextState(State::IntroPaused, Event::Resume) == State::IntroRunning);
	CHECK(!nextState(State::OvertimeRunning, Event::Resume).has_value());
}

TEST_CASE("state machine: stop always reaches idle when active")
{
	for (State s : kAllStates) {
		const auto n = nextState(s, Event::Stop);
		if (s == State::Idle)
			CHECK(!n.has_value());
		else
			CHECK(n == State::Idle);
	}
}

TEST_CASE("state machine: fault goes to error except from idle")
{
	for (State s : kAllStates) {
		const auto n = nextState(s, Event::Fault);
		if (s == State::Idle)
			CHECK(!n.has_value());
		else
			CHECK(n == State::Error);
	}
}

TEST_CASE("state machine: go live allowed at any point of the intro")
{
	for (State s : {State::Ready, State::IntroRunning, State::IntroPaused, State::TransitionToOvertime,
			State::OvertimeRunning})
		CHECK(nextState(s, Event::GoLive) == State::TransitionToLive);
	CHECK(!nextState(State::Idle, Event::GoLive).has_value());
	CHECK(!nextState(State::Completed, Event::GoLive).has_value());
}

TEST_CASE("state machine: internal events are not commands")
{
	CHECK(isCommand(Event::Start));
	CHECK(isCommand(Event::GoLive));
	CHECK(!isCommand(Event::CountdownExpired));
	CHECK(!isCommand(Event::Fault));
	CHECK(commandFromString("StartIntro") == Event::Start);
	CHECK(commandFromString("SkipToOvertime") == Event::SkipToOvertime);
	CHECK(!commandFromString("CountdownExpired").has_value());
	CHECK(!commandFromString("nonsense").has_value());
	for (State s : kAllStates)
		CHECK(stateFromString(toString(s)) == s);
}
