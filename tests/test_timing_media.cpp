// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include "core/countdown_format.hpp"
#include "core/trigger_guard.hpp"
#include "media/playback_plan.hpp"
#include "timing/clock.hpp"
#include "transitions/curves.hpp"

using namespace sp;

TEST_CASE("stopwatch: pauses and resumes without drift")
{
	Stopwatch w;
	CHECK_EQ(w.elapsed(100), 0);
	w.start(1000);
	CHECK_EQ(w.elapsed(1500), 500);
	w.pause(2000);
	CHECK_EQ(w.elapsed(99999), 1000);
	w.resume(5000);
	CHECK_EQ(w.elapsed(5250), 1250);
	w.pause(6000);
	w.pause(7000); // double pause ignored
	CHECK_EQ(w.elapsed(8000), 2000);
	w.reset();
	CHECK(!w.started());
	w.resume(9000); // resume without start ignored
	CHECK(!w.running());
}

TEST_CASE("stopwatch: a clock that appears to go backwards never yields negative time")
{
	Stopwatch w;
	w.start(1000);
	CHECK_EQ(w.elapsed(500), 0);
}

TEST_CASE("format: countdown formats")
{
	CHECK_EQ(formatRemaining(secToNs(300), CountdownFormat::MinutesSeconds), std::string("05:00"));
	CHECK_EQ(formatRemaining(secToNs(300) - 1, CountdownFormat::MinutesSeconds), std::string("05:00"));
	CHECK_EQ(formatRemaining(secToNs(299), CountdownFormat::MinutesSeconds), std::string("04:59"));
	CHECK_EQ(formatRemaining(1, CountdownFormat::MinutesSeconds), std::string("00:01"));
	CHECK_EQ(formatRemaining(0, CountdownFormat::MinutesSeconds), std::string("00:00"));
	CHECK_EQ(formatRemaining(-5, CountdownFormat::MinutesSeconds), std::string("00:00"));
	CHECK_EQ(formatRemaining(secToNs(7325), CountdownFormat::MinutesSeconds), std::string("122:05"));
	CHECK_EQ(formatRemaining(secToNs(7325), CountdownFormat::HoursMinutesSeconds), std::string("02:02:05"));
	CHECK_EQ(formatRemaining(secToNs(305), CountdownFormat::SecondsOnly), std::string("305"));
	CHECK_EQ(formatRemaining(secToNs(305), CountdownFormat::Verbose), std::string("5 min 05 s"));
	CHECK_EQ(formatRemaining(secToNs(42), CountdownFormat::Verbose), std::string("42 s"));
	UnitLabels fr{"h", "min", "s"};
	CHECK_EQ(formatRemaining(secToNs(3725), CountdownFormat::Verbose, fr), std::string("1 h 2 min 05 s"));
	CHECK_EQ(formatOvertime(msToNs(42'900), CountdownFormat::MinutesSeconds), std::string("+00:42"));
	CHECK_EQ(waitingAnimationText("Soon", msToNs(1100)), std::string("Soon.."));
}

TEST_CASE("playback plan: matching durations need no adaptation")
{
	const auto p = resolvePlayback(secToNs(300), secToNs(300) + msToNs(40), DurationPolicy::AdaptSpeed);
	CHECK(p.durationsMatch);
	CHECK_EQ(p.speedPercent, 100);
	CHECK(!p.loopIntro);
	CHECK_EQ(p.countdown, secToNs(300));
}

TEST_CASE("playback plan: mismatch policies")
{
	const Nanos cd = secToNs(300);
	const Nanos video = secToNs(200);
	CHECK(resolvePlayback(cd, video, DurationPolicy::LoopVideo).loopIntro);
	CHECK(!resolvePlayback(cd, video, DurationPolicy::FreezeLastFrame).clearOnEnd);
	CHECK(resolvePlayback(cd, video, DurationPolicy::StopAtEnd).clearOnEnd);
	CHECK_EQ(resolvePlayback(cd, video, DurationPolicy::MatchVideoDuration).countdown, video);
	const auto speed = resolvePlayback(cd, video, DurationPolicy::AdaptSpeed);
	CHECK_EQ(speed.speedPercent, 67);
	CHECK(!speed.speedClamped);
	const auto clamp = resolvePlayback(secToNs(10), secToNs(300), DurationPolicy::AdaptSpeed);
	CHECK_EQ(clamp.speedPercent, kMaxSpeedPercent);
	CHECK(clamp.speedClamped);
	// Unknown video duration: requested countdown is kept.
	CHECK_EQ(resolvePlayback(cd, 0, DurationPolicy::MatchVideoDuration).countdown, cd);
}

TEST_CASE("playback plan: expected media time for sync")
{
	PlaybackPlan once;
	CHECK(expectedMediaTime(secToNs(10), secToNs(30), once) == secToNs(10));
	CHECK(!expectedMediaTime(secToNs(31), secToNs(30), once).has_value());
	PlaybackPlan loop;
	loop.loopIntro = true;
	CHECK(expectedMediaTime(secToNs(65), secToNs(30), loop) == secToNs(5));
	PlaybackPlan half;
	half.speedPercent = 50;
	CHECK(expectedMediaTime(secToNs(20), secToNs(30), half) == secToNs(10));
}

TEST_CASE("transitions: visual mixes are bounded and reach their targets")
{
	for (auto type : {VisualTransition::Cut, VisualTransition::Fade, VisualTransition::FadeToBlack,
			  VisualTransition::Crossfade}) {
		for (int i = 0; i <= 100; ++i) {
			const auto m = visualMix(type, i / 100.0);
			CHECK(m.intro >= 0.0 && m.intro <= 1.0);
			CHECK(m.overtime >= 0.0 && m.overtime <= 1.0);
			CHECK(m.black >= 0.0 && m.black <= 1.0);
		}
		const auto start = visualMix(type, 0.0);
		const auto end = visualMix(type, 1.0);
		CHECK_NEAR(start.intro, 1.0, 1e-9);
		CHECK_NEAR(start.overtime, 0.0, 1e-9);
		CHECK_NEAR(end.intro, 0.0, 1e-9);
		CHECK_NEAR(end.overtime, 1.0, 1e-9);
		CHECK_NEAR(end.black, 0.0, 1e-9);
	}
	CHECK_NEAR(visualMix(VisualTransition::FadeToBlack, 0.5).black, 1.0, 1e-9);
}

TEST_CASE("transitions: equal-power audio crossfade keeps constant power")
{
	for (int i = 0; i <= 20; ++i) {
		const auto a = audioCrossfade(VisualTransition::Crossfade, i / 20.0);
		CHECK_NEAR(a.intro * a.intro + a.overtime * a.overtime, 1.0, 1e-9);
	}
}

TEST_CASE("audio defaults: embedded audio, no monitoring, fade-out on go-live")
{
	const AudioSettings d;
	CHECK(d.mode == AudioSourceMode::VideoAudio);
	CHECK(!d.monitor);
	CHECK(!d.cutOnGoLive);
	AudioPhase intro;
	intro.introAudible = true;
	intro.sinceIntroStart = secToNs(10);
	CHECK_NEAR(computeLayerGains(d, VisualTransition::Crossfade, intro).intro, 1.0, 1e-9);
}

TEST_CASE("audio gains: modes, fades and music continuity")
{
	AudioSettings a;
	a.introVolume = 0.8;
	a.overtimeVolume = 0.5;
	a.musicVolume = 0.4;
	a.masterVolume = 1.0;
	a.fadeIn = secToNs(2);
	a.fadeOut = secToNs(2);

	AudioPhase intro;
	intro.introAudible = true;
	intro.sinceIntroStart = secToNs(1);
	a.mode = AudioSourceMode::VideoAudio;
	auto g = computeLayerGains(a, VisualTransition::Crossfade, intro);
	CHECK_NEAR(g.intro, 0.4, 1e-9); // half-way through the fade-in
	CHECK_NEAR(g.music, 0.0, 1e-9);

	a.mode = AudioSourceMode::Mix;
	AudioPhase mid;
	mid.introAudible = mid.overtimeAudible = true;
	mid.sinceIntroStart = secToNs(300);
	mid.overtimeBlend = 0.5;
	const auto g1 = computeLayerGains(a, VisualTransition::Crossfade, mid);
	AudioPhase over;
	over.overtimeAudible = true;
	over.sinceIntroStart = secToNs(305);
	over.overtimeBlend = 1.0;
	const auto g2 = computeLayerGains(a, VisualTransition::Crossfade, over);
	CHECK_NEAR(g1.music, 0.4, 1e-9); // music unaffected by the phase change
	CHECK_NEAR(g2.music, 0.4, 1e-9);
	CHECK_NEAR(g2.overtime, 0.5, 1e-9);

	over.fadingOut = true;
	over.sinceFadeOutStart = secToNs(1);
	CHECK_NEAR(computeLayerGains(a, VisualTransition::Crossfade, over).music, 0.2, 1e-9);

	// Immediate stop when going live: silent from the first instant.
	a.cutOnGoLive = true;
	over.sinceFadeOutStart = 0;
	const auto cut = computeLayerGains(a, VisualTransition::Crossfade, over);
	CHECK_NEAR(cut.intro + cut.overtime + cut.music, 0.0, 1e-12);
	over.fadingOut = false;
	CHECK_NEAR(computeLayerGains(a, VisualTransition::Crossfade, over).overtime, 0.5, 1e-9); // only on go-live
	over.fadingOut = true;
	over.sinceFadeOutStart = secToNs(1);
	a.cutOnGoLive = false;

	a.muted = true;
	const auto m = computeLayerGains(a, VisualTransition::Crossfade, over);
	CHECK_NEAR(m.intro + m.overtime + m.music, 0.0, 1e-12);
	a.muted = false;
	a.mode = AudioSourceMode::Silent;
	const auto si = computeLayerGains(a, VisualTransition::Crossfade, over);
	CHECK_NEAR(si.intro + si.overtime + si.music, 0.0, 1e-12);
}

TEST_CASE("trigger guard: suppresses duplicates within the cooldown")
{
	TriggerGuard g(secToNs(2));
	CHECK(g.tryFire(secToNs(10)));
	CHECK(!g.tryFire(secToNs(11)));
	CHECK(g.tryFire(secToNs(12)));
	g.reset();
	CHECK(g.tryFire(secToNs(12)));
}

TEST_CASE("color: OBS ABGR round trip")
{
	const Color c{0x80112233u};
	CHECK_EQ(c.toObsAbgr(), 0x80332211u);
	CHECK(Color::fromObsAbgr(c.toObsAbgr()) == c);
}
