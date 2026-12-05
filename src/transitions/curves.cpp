// SPDX-License-Identifier: GPL-2.0-or-later
#include "transitions/curves.hpp"

#include <cmath>

namespace sp {

namespace {
constexpr double kHalfPi = 1.57079632679489661923;
}

double clamp01(double v) noexcept
{
	return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

double smoothstep(double t) noexcept
{
	t = clamp01(t);
	return t * t * (3.0 - 2.0 * t);
}

double progress(Nanos elapsedSinceStart, Nanos duration) noexcept
{
	if (duration <= 0)
		return 1.0;
	return clamp01(static_cast<double>(elapsedSinceStart) / static_cast<double>(duration));
}

VisualMix visualMix(VisualTransition type, double t) noexcept
{
	t = clamp01(t);
	VisualMix m;
	switch (type) {
	case VisualTransition::Cut:
		m.intro = t >= 1.0 ? 0.0 : 1.0;
		m.overtime = t >= 1.0 ? 1.0 : 0.0;
		break;
	case VisualTransition::Fade:
		// Overtime fades in over a static intro, which is removed at the end.
		m.intro = t >= 1.0 ? 0.0 : 1.0;
		m.overtime = smoothstep(t);
		break;
	case VisualTransition::Crossfade:
		m.intro = 1.0 - smoothstep(t);
		m.overtime = smoothstep(t);
		break;
	case VisualTransition::FadeToBlack:
		if (t < 0.5) {
			m.intro = 1.0;
			m.black = smoothstep(t * 2.0);
			m.overtime = 0.0;
		} else {
			m.intro = 0.0;
			m.black = 1.0 - smoothstep((t - 0.5) * 2.0);
			m.overtime = 1.0;
		}
		break;
	}
	return m;
}

AudioMix audioCrossfade(VisualTransition type, double t) noexcept
{
	t = clamp01(t);
	AudioMix a;
	switch (type) {
	case VisualTransition::Cut:
		a.intro = t >= 1.0 ? 0.0 : 1.0;
		a.overtime = t >= 1.0 ? 1.0 : 0.0;
		break;
	case VisualTransition::Fade:
	case VisualTransition::Crossfade:
		a.intro = std::cos(t * kHalfPi);
		a.overtime = std::sin(t * kHalfPi);
		break;
	case VisualTransition::FadeToBlack:
		a.intro = t < 0.5 ? 1.0 - t * 2.0 : 0.0;
		a.overtime = t < 0.5 ? 0.0 : (t - 0.5) * 2.0;
		break;
	}
	return a;
}

double fadeInGain(Nanos sinceStart, Nanos duration) noexcept
{
	return progress(sinceStart, duration);
}

double fadeOutGain(Nanos sinceStart, Nanos duration) noexcept
{
	return 1.0 - progress(sinceStart, duration);
}

LayerGains computeLayerGains(const AudioSettings &audio, VisualTransition transition, const AudioPhase &phase) noexcept
{
	LayerGains g;
	if (audio.muted || audio.mode == AudioSourceMode::Silent)
		return g;
	if (phase.fadingOut && audio.cutOnGoLive)
		return g; // immediate stop when going live

	const bool videoAudio = audio.mode == AudioSourceMode::VideoAudio || audio.mode == AudioSourceMode::Mix;
	const bool music = audio.mode == AudioSourceMode::ExternalMusic || audio.mode == AudioSourceMode::Mix;

	const AudioMix x = audioCrossfade(transition, phase.overtimeBlend);
	const double fadeIn = fadeInGain(phase.sinceIntroStart, audio.fadeIn);
	const double fadeOut = phase.fadingOut ? fadeOutGain(phase.sinceFadeOutStart, audio.fadeOut) : 1.0;
	const double master = clamp01(audio.masterVolume) * fadeOut;

	if (videoAudio) {
		if (phase.introAudible)
			g.intro = clamp01(audio.introVolume) * x.intro * fadeIn * master;
		if (phase.overtimeAudible)
			g.overtime = clamp01(audio.overtimeVolume) * x.overtime * master;
	}
	// Music is independent of the intro->overtime transition: it never restarts
	// or dips between the two phases.
	if (music && (phase.introAudible || phase.overtimeAudible))
		g.music = clamp01(audio.musicVolume) * fadeIn * master;
	return g;
}

} // namespace sp
