// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/presentation.hpp"

#include <cmath>

namespace sp {

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

bool visibleState(State st)
{
	return st != State::Idle && st != State::Preloading && st != State::Error;
}

float pulseScale(Nanos t)
{
	return 1.0f + 0.03f * static_cast<float>(std::sin(kTwoPi * static_cast<double>(t) / kNsPerSec));
}

} // namespace

TextPresentation presentText(const Snapshot &s, const UnitLabels &units)
{
	TextPresentation out;
	const auto &cd = s.profile.countdownSettings;
	if (!visibleState(s.state) || !cd.enabled)
		return out;

	const auto &anim = cd.animation;
	const bool running = s.state == State::IntroRunning;

	if (!s.inOvertimePhase) {
		out.visible = true;
		out.text = formatRemaining(s.remaining, cd.format, units);
		out.color = cd.style.color;
		const auto secs = displaySecondsRemaining(s.remaining);
		if (anim.finalColorChange && secs > 0 && secs <= anim.finalSeconds &&
		    (running || s.state == State::IntroPaused))
			out.color = anim.finalColor;
		if (anim.fadeIn && (running || s.state == State::IntroPaused))
			out.opacity = static_cast<float>(progress(s.elapsed, kNsPerSec));
		if (anim.pulse && running)
			out.scale *= pulseScale(s.elapsed);
		if (anim.tickBounce && running) {
			const Nanos intoSecond = (kNsPerSec - s.remaining % kNsPerSec) % kNsPerSec;
			const double k = 1.0 - static_cast<double>(intoSecond) / msToNs(200);
			if (k > 0.0)
				out.scale *= static_cast<float>(1.0 + 0.08 * k);
		}
		return out;
	}

	// Overtime phase (including the intro->overtime transition, going live and
	// the frozen state after completion).
	const float fadeInOvertime = static_cast<float>(s.overtimeTransition);
	const auto &ot = s.profile.overtime;
	switch (ot.display) {
	case OvertimeDisplay::Hide:
		if (s.overtimeTransition < 1.0) {
			out.visible = true;
			out.text = formatRemaining(0, cd.format, units);
			out.color = cd.style.color;
			out.opacity = 1.0f - fadeInOvertime;
		}
		return out;
	case OvertimeDisplay::KeepZero:
		out.visible = true;
		out.text = formatRemaining(0, cd.format, units);
		out.color = cd.style.color;
		return out;
	case OvertimeDisplay::CustomText:
		out.visible = !ot.customText.empty();
		out.text = ot.customText;
		break;
	case OvertimeDisplay::ElapsedOvertime:
		out.visible = true;
		out.text = formatOvertime(s.overtimeElapsed, cd.format, units);
		break;
	case OvertimeDisplay::WaitingAnimation:
		out.visible = true;
		out.text = waitingAnimationText(ot.customText, s.overtimeElapsed);
		if (s.state == State::OvertimeRunning)
			out.scale *= pulseScale(s.overtimeElapsed);
		break;
	}
	out.overtimeStyle = true;
	out.color = ot.textStyle.color;
	out.opacity = fadeInOvertime;
	return out;
}

LayerPresentation presentLayers(const Snapshot &s)
{
	LayerPresentation out;
	if (!visibleState(s.state))
		return out;
	if (!s.inOvertimePhase) {
		out.intro = 1.0f;
		return out;
	}
	if (s.profile.overtime.mode == OvertimeMode::LastIntroFrame) {
		// The paused intro *is* the overtime picture.
		out.intro = 1.0f;
		return out;
	}
	const VisualMix m = visualMix(s.profile.transitions.toOvertime, s.overtimeTransition);
	out.intro = static_cast<float>(m.intro);
	out.overtime = static_cast<float>(m.overtime);
	out.black = static_cast<float>(m.black);
	return out;
}

AudioPhase presentAudio(const Snapshot &s)
{
	AudioPhase a;
	const bool playing = s.state == State::IntroRunning || s.state == State::TransitionToOvertime ||
			     s.state == State::OvertimeRunning || s.state == State::TransitionToLive;
	if (!playing)
		return a;
	a.introAudible = s.introPhase || (s.inOvertimePhase && s.overtimeTransition < 1.0);
	a.overtimeAudible = s.inOvertimePhase && s.profile.overtime.mode == OvertimeMode::VideoLoop;
	a.sinceIntroStart = s.elapsed;
	a.overtimeBlend = s.inOvertimePhase ? s.overtimeTransition : 0.0;
	a.fadingOut = s.goingLive;
	a.sinceFadeOutStart = s.sinceLiveStart;
	return a;
}

} // namespace sp
