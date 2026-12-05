// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - explicit intro state machine (pure transition table).
#pragma once

#include <optional>
#include <string_view>

namespace sp {

enum class State {
	Idle,
	Preloading,
	Ready,
	IntroRunning,
	IntroPaused,
	TransitionToOvertime,
	OvertimeRunning,
	TransitionToLive,
	Completed,
	Error,
};

// Everything that can make the machine move: user commands and internal events.
enum class Event {
	// Commands (UI, hotkeys, obs-websocket, automation triggers)
	Preload,
	Start,
	Pause,
	Resume,
	Reset,
	SkipToOvertime,
	GoLive,
	Stop,
	// Internal events
	PreloadSucceeded,
	PreloadFailed,
	CountdownExpired,
	OvertimeTransitionDone,
	LiveTransitionDone,
	Fault,
};

// Returns the next state, or std::nullopt if the event is not accepted in `from`.
// The table is total and side-effect free; side effects live in IntroController.
std::optional<State> nextState(State from, Event ev) noexcept;

bool isCommand(Event ev) noexcept;
bool isActive(State s) noexcept; // intro or overtime visible / in progress

std::string_view toString(State s) noexcept;
std::string_view toString(Event e) noexcept;
std::optional<State> stateFromString(std::string_view s) noexcept;
std::optional<Event> commandFromString(std::string_view s) noexcept;

} // namespace sp
