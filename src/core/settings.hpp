// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - plain configuration model shared by every layer.
//
// These structs are pure data (no OBS, no Qt). Profiles serialize them, the
// controller consumes them, the OBS layer maps them onto sources.
#pragma once

#include <cstdint>
#include <string>

#include "timing/clock.hpp"

namespace sp {

// What to do when the intro video and the countdown have different durations.
enum class DurationPolicy {
	StopAtEnd,          // play once; if shorter, show nothing after it ends
	LoopVideo,          // repeat the intro video until the countdown ends
	FreezeLastFrame,    // play once; keep the last frame until the countdown ends
	MatchVideoDuration, // countdown duration := video duration
	AdaptSpeed,         // change playback speed (explicit opt-in only)
};

enum class OvertimeMode {
	VideoLoop,
	StaticImage,
	SolidColor,
	LastIntroFrame,
	ExistingSource,
};

enum class CountdownFormat {
	MinutesSeconds,      // MM:SS
	HoursMinutesSeconds, // HH:MM:SS
	Verbose,             // "4 min 05 s"
	SecondsOnly,         // "305"
};

enum class OvertimeDisplay {
	Hide,
	KeepZero,
	CustomText,
	ElapsedOvertime, // "+00:42"
	WaitingAnimation,
};

enum class TextAlign { Left, Center, Right };

enum class VisualTransition { Cut, Fade, FadeToBlack, Crossfade };

// How the scene switch to the destination scene is performed.
enum class LiveTransition { ObsCurrent, Cut, Fade, FadeToBlack };

enum class AudioSourceMode {
	VideoAudio,    // audio embedded in intro / overtime videos
	ExternalMusic, // only the external music track
	Mix,           // both
	Silent,
};

struct Color {
	// 0xAARRGGBB
	std::uint32_t argb = 0xFFFFFFFFu;

	static constexpr Color fromArgb(std::uint32_t v) { return Color{v}; }
	constexpr std::uint8_t a() const { return static_cast<std::uint8_t>(argb >> 24); }
	constexpr std::uint8_t r() const { return static_cast<std::uint8_t>(argb >> 16); }
	constexpr std::uint8_t g() const { return static_cast<std::uint8_t>(argb >> 8); }
	constexpr std::uint8_t b() const { return static_cast<std::uint8_t>(argb); }
	// OBS stores colors as 0xAABBGGRR.
	constexpr std::uint32_t toObsAbgr() const
	{
		return (argb & 0xFF00FF00u) | ((argb & 0x00FF0000u) >> 16) | ((argb & 0x000000FFu) << 16);
	}
	static constexpr Color fromObsAbgr(std::uint32_t abgr)
	{
		return Color{(abgr & 0xFF00FF00u) | ((abgr & 0x00FF0000u) >> 16) | ((abgr & 0x000000FFu) << 16)};
	}
	friend constexpr bool operator==(Color x, Color y) { return x.argb == y.argb; }
};

struct TextStyle {
	std::string fontFamily = "Arial";
	int fontSize = 96;   // points, as used by OBS text sources
	bool bold = true;
	bool italic = false;
	Color color{0xFFFFFFFFu};
	double opacity = 1.0; // 0..1
	bool outline = true;
	int outlineSize = 4;
	Color outlineColor{0xFF000000u};
	bool shadow = true;
	int shadowOffsetX = 4;
	int shadowOffsetY = 4;
	Color shadowColor{0xB0000000u};
	bool gradient = false;
	Color gradientColor{0xFF7FB2FFu};
	TextAlign align = TextAlign::Center;
	double positionX = 0.5; // anchor, fraction of the canvas (0..1)
	double positionY = 0.5;
	int marginX = 0; // pixels
	int marginY = 0;
	double scale = 1.0;
};

struct CountdownAnimation {
	bool fadeIn = true;
	bool pulse = false;
	bool tickBounce = false; // small scale bump when the second changes
	bool finalColorChange = true;
	int finalSeconds = 10;
	Color finalColor{0xFFFF5050u};
};

struct CountdownSettings {
	bool enabled = true;
	CountdownFormat format = CountdownFormat::MinutesSeconds;
	TextStyle style{};
	CountdownAnimation animation{};
};

struct OvertimeSettings {
	OvertimeMode mode = OvertimeMode::VideoLoop;
	std::string videoPath;
	std::string imagePath;
	Color color{0xFF101018u};
	std::string sourceName; // for ExistingSource
	OvertimeDisplay display = OvertimeDisplay::CustomText;
	std::string customText = "Starting any moment...";
	TextStyle textStyle{};
};

struct AudioSettings {
	AudioSourceMode mode = AudioSourceMode::VideoAudio;
	std::string musicPath;
	double introVolume = 1.0;    // linear 0..1
	double overtimeVolume = 1.0;
	double musicVolume = 0.6;
	double masterVolume = 1.0;
	bool muted = false;
	Nanos fadeIn = msToNs(1500);
	Nanos fadeOut = msToNs(1500);
	Nanos crossfade = msToNs(1000);
	bool monitor = false;      // also play on the OBS monitoring device
	bool cutOnGoLive = false;  // silence immediately when going live (no fade-out)
};

struct TransitionSettings {
	VisualTransition toOvertime = VisualTransition::Crossfade;
	Nanos toOvertimeDuration = msToNs(800);
	LiveTransition toLive = LiveTransition::ObsCurrent;
	Nanos toLiveDuration = msToNs(1000);
};

struct TriggerSettings {
	bool onStreamStart = false;
	bool onIntroSceneActivated = false;
	std::string introSceneName;
	bool onSourceActivated = false;
	// Studio Mode: only a scene/source that reaches Program can trigger.
	// When false, triggers are ignored entirely while Studio Mode is on.
	bool studioModeTriggerOnProgram = true;
	bool autoGoLiveAfterOvertime = false; // default: manual go-live
	Nanos autoGoLiveDelay = secToNs(0);
};

struct Profile {
	std::string name = "Default";
	Nanos countdown = secToNs(300);
	std::string introVideoPath;
	DurationPolicy durationPolicy = DurationPolicy::StopAtEnd;
	std::string destinationScene;
	bool hardwareDecoding = true;
	CountdownSettings countdownSettings{};
	OvertimeSettings overtime{};
	AudioSettings audio{};
	TransitionSettings transitions{};
	TriggerSettings triggers{};
};

} // namespace sp
