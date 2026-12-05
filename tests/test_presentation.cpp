// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include "core/presentation.hpp"

using namespace sp;

namespace {
Profile baseProfile()
{
	Profile p;
	p.countdown = secToNs(300);
	p.countdownSettings.animation.fadeIn = false;
	p.countdownSettings.animation.finalSeconds = 10;
	p.transitions.toOvertime = VisualTransition::Crossfade;
	p.transitions.toOvertimeDuration = secToNs(1);
	return p;
}
} // namespace

TEST_CASE("presentation: nothing is shown while idle")
{
	ManualClock clock;
	IntroController c(clock);
	const auto s = c.snapshot();
	CHECK(!presentText(s).visible);
	const auto l = presentLayers(s);
	CHECK(l.intro == 0.0f && l.overtime == 0.0f);
}

TEST_CASE("presentation: intro shows countdown and final color")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(baseProfile(), 0);
	c.dispatch(Event::Start);
	auto t = presentText(c.snapshot());
	CHECK(t.visible);
	CHECK_EQ(t.text, std::string("05:00"));
	CHECK(!t.overtimeStyle);
	clock.advance(secToNs(295));
	c.tick();
	t = presentText(c.snapshot());
	CHECK_EQ(t.text, std::string("00:05"));
	CHECK(t.color == baseProfile().countdownSettings.animation.finalColor);
	CHECK_NEAR(presentLayers(c.snapshot()).intro, 1.0, 1e-6);
}

TEST_CASE("presentation: overtime display modes")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = baseProfile();
	p.overtime.display = OvertimeDisplay::ElapsedOvertime;
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(342));
	c.tick();
	auto s = c.snapshot();
	CHECK(s.state == State::OvertimeRunning);
	auto t = presentText(s);
	CHECK_EQ(t.text, std::string("+00:42"));
	CHECK(t.overtimeStyle);
	const auto l = presentLayers(s);
	CHECK_NEAR(l.overtime, 1.0, 1e-6);
	CHECK_NEAR(l.intro, 0.0, 1e-6);

	c.dispatch(Event::Stop);
	p.overtime.display = OvertimeDisplay::Hide;
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(310));
	c.tick();
	CHECK(!presentText(c.snapshot()).visible);

	c.dispatch(Event::Stop);
	p.overtime.display = OvertimeDisplay::CustomText;
	p.overtime.customText = "Le live commence bientôt...";
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(310));
	c.tick();
	t = presentText(c.snapshot());
	CHECK(t.visible);
	CHECK_EQ(t.text, p.overtime.customText);
}

TEST_CASE("presentation: crossfade midway and last-frame mode")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = baseProfile();
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(300) + msToNs(500));
	c.tick();
	auto s = c.snapshot();
	CHECK(s.state == State::TransitionToOvertime);
	auto l = presentLayers(s);
	CHECK_NEAR(l.intro, 0.5, 1e-6);
	CHECK_NEAR(l.overtime, 0.5, 1e-6);
	const auto a = presentAudio(s);
	CHECK(a.introAudible && a.overtimeAudible);
	CHECK_NEAR(a.overtimeBlend, 0.5, 1e-9);

	c.dispatch(Event::Stop);
	p.overtime.mode = OvertimeMode::LastIntroFrame;
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(400));
	c.tick();
	l = presentLayers(c.snapshot());
	CHECK_NEAR(l.intro, 1.0, 1e-6);
	CHECK_NEAR(l.overtime, 0.0, 1e-6);
	CHECK(!presentAudio(c.snapshot()).overtimeAudible);
}

TEST_CASE("presentation: countdown fully disabled")
{
	ManualClock clock;
	IntroController c(clock);
	auto p = baseProfile();
	p.countdownSettings.enabled = false;
	c.setProfile(p, 0);
	c.dispatch(Event::Start);
	CHECK(!presentText(c.snapshot()).visible);
	clock.advance(secToNs(400));
	c.tick();
	CHECK(!presentText(c.snapshot()).visible);
}

TEST_CASE("presentation: audio fades out while going live")
{
	ManualClock clock;
	IntroController c(clock);
	c.setProfile(baseProfile(), 0);
	c.dispatch(Event::Start);
	clock.advance(secToNs(10));
	c.dispatch(Event::GoLive);
	clock.advance(msToNs(300));
	const auto a = presentAudio(c.snapshot());
	CHECK(a.fadingOut);
	CHECK_EQ(a.sinceFadeOutStart, msToNs(300));
	c.reportLiveTransitionResult(true);
	const auto done = presentAudio(c.snapshot());
	CHECK(!done.introAudible && !done.overtimeAudible);
}
