// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/state_machine.hpp"

#include <array>
#include <utility>

namespace sp {

std::optional<State> nextState(State from, Event ev) noexcept
{
	using S = State;
	using E = Event;

	// Fault always lands in Error, except from Idle (nothing to fail).
	if (ev == E::Fault)
		return from == S::Idle ? std::nullopt : std::optional<State>(S::Error);

	switch (from) {
	case S::Idle:
		switch (ev) {
		case E::Preload:
		case E::Start:
			return S::Preloading;
		default:
			return std::nullopt;
		}
	case S::Preloading:
		switch (ev) {
		case E::PreloadSucceeded:
			return S::Ready;
		case E::PreloadFailed:
			return S::Error;
		case E::Stop:
		case E::Reset:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::Ready:
		switch (ev) {
		case E::Start:
			return S::IntroRunning;
		case E::Preload:
			return S::Preloading;
		case E::SkipToOvertime:
			return S::TransitionToOvertime;
		case E::GoLive:
			return S::TransitionToLive;
		case E::Stop:
		case E::Reset:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::IntroRunning:
		switch (ev) {
		case E::Pause:
			return S::IntroPaused;
		case E::CountdownExpired:
		case E::SkipToOvertime:
			return S::TransitionToOvertime;
		case E::GoLive:
			return S::TransitionToLive;
		case E::Reset:
			return S::Ready;
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::IntroPaused:
		switch (ev) {
		case E::Resume:
			return S::IntroRunning;
		case E::SkipToOvertime:
			return S::TransitionToOvertime;
		case E::GoLive:
			return S::TransitionToLive;
		case E::Reset:
			return S::Ready;
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::TransitionToOvertime:
		switch (ev) {
		case E::OvertimeTransitionDone:
			return S::OvertimeRunning;
		case E::GoLive:
			return S::TransitionToLive;
		case E::Reset:
			return S::Ready;
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::OvertimeRunning:
		switch (ev) {
		case E::GoLive:
			return S::TransitionToLive;
		case E::Reset:
			return S::Ready;
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::TransitionToLive:
		switch (ev) {
		case E::LiveTransitionDone:
			return S::Completed;
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::Completed:
		switch (ev) {
		case E::Start:
		case E::Preload:
			return S::Preloading;
		case E::Reset:
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	case S::Error:
		switch (ev) {
		case E::Start:
		case E::Preload:
			return S::Preloading;
		case E::Reset:
		case E::Stop:
			return S::Idle;
		default:
			return std::nullopt;
		}
	}
	return std::nullopt;
}

bool isCommand(Event ev) noexcept
{
	switch (ev) {
	case Event::Preload:
	case Event::Start:
	case Event::Pause:
	case Event::Resume:
	case Event::Reset:
	case Event::SkipToOvertime:
	case Event::GoLive:
	case Event::Stop:
		return true;
	default:
		return false;
	}
}

bool isActive(State s) noexcept
{
	switch (s) {
	case State::IntroRunning:
	case State::IntroPaused:
	case State::TransitionToOvertime:
	case State::OvertimeRunning:
	case State::TransitionToLive:
		return true;
	default:
		return false;
	}
}

namespace {
constexpr std::array<std::pair<State, std::string_view>, 10> kStateNames{{
	{State::Idle, "IDLE"},
	{State::Preloading, "PRELOADING"},
	{State::Ready, "READY"},
	{State::IntroRunning, "INTRO_RUNNING"},
	{State::IntroPaused, "INTRO_PAUSED"},
	{State::TransitionToOvertime, "TRANSITION_TO_OVERTIME"},
	{State::OvertimeRunning, "OVERTIME_RUNNING"},
	{State::TransitionToLive, "TRANSITION_TO_LIVE"},
	{State::Completed, "COMPLETED"},
	{State::Error, "ERROR"},
}};

constexpr std::array<std::pair<Event, std::string_view>, 14> kEventNames{{
	{Event::Preload, "Preload"},
	{Event::Start, "StartIntro"},
	{Event::Pause, "PauseIntro"},
	{Event::Resume, "ResumeIntro"},
	{Event::Reset, "ResetIntro"},
	{Event::SkipToOvertime, "SkipToOvertime"},
	{Event::GoLive, "GoLive"},
	{Event::Stop, "StopIntro"},
	{Event::PreloadSucceeded, "PreloadSucceeded"},
	{Event::PreloadFailed, "PreloadFailed"},
	{Event::CountdownExpired, "CountdownExpired"},
	{Event::OvertimeTransitionDone, "OvertimeTransitionDone"},
	{Event::LiveTransitionDone, "LiveTransitionDone"},
	{Event::Fault, "Fault"},
}};
} // namespace

std::string_view toString(State s) noexcept
{
	for (const auto &[k, v] : kStateNames)
		if (k == s)
			return v;
	return "UNKNOWN";
}

std::string_view toString(Event e) noexcept
{
	for (const auto &[k, v] : kEventNames)
		if (k == e)
			return v;
	return "Unknown";
}

std::optional<State> stateFromString(std::string_view s) noexcept
{
	for (const auto &[k, v] : kStateNames)
		if (v == s)
			return k;
	return std::nullopt;
}

std::optional<Event> commandFromString(std::string_view s) noexcept
{
	for (const auto &[k, v] : kEventNames)
		if (v == s && isCommand(k))
			return k;
	return std::nullopt;
}

} // namespace sp
