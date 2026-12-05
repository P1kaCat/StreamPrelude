// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include <nlohmann/json.hpp>

#include "profiles/profile_store.hpp"
#include "websocket/remote_commands.hpp"

using namespace sp;
using nlohmann::json;

namespace {
struct Fixture {
	ManualClock clock;
	IntroController controller{clock};
	ProfileStore store;
	remote::RemoteHost host;

	Fixture()
	{
		store.create("Gaming");
		host.controller = &controller;
		host.profileNames = [this] {
			std::vector<std::string> n;
			for (const auto &p : store.profiles())
				n.push_back(p.name);
			return n;
		};
		host.activeProfile = [this] { return store.activeName(); };
		host.setActiveProfile = [this](const std::string &name) -> std::string {
			const auto e = store.setActive(name);
			if (e != ProfileError::None)
				return std::string(profileErrorKey(e));
			controller.setProfile(store.active(), 0);
			return {};
		};
	}

	json call(const std::string &type, const std::string &req = "{}")
	{
		return json::parse(remote::handleRequest(host, type, req));
	}
};
} // namespace

TEST_CASE("remote: every documented request is handled")
{
	Fixture f;
	for (const auto &t : remote::requestTypes()) {
		const json r = f.call(t, R"({"profileName":"Gaming"})");
		CHECK(r.contains("ok"));
		CHECK(!(r.contains("error") && r["error"] == "Remote.Error.UnknownRequest"));
	}
	CHECK(f.call("Nope")["error"] == "Remote.Error.UnknownRequest");
}

TEST_CASE("remote: command flow and status")
{
	Fixture f;
	auto r = f.call("StartIntro");
	CHECK(r["ok"] == true);
	CHECK(r["state"] == "INTRO_RUNNING");
	CHECK(f.call("StartIntro")["result"] == "ignored");
	CHECK(f.call("PauseIntro")["state"] == "INTRO_PAUSED");
	CHECK(f.call("ResumeIntro")["state"] == "INTRO_RUNNING");
	f.clock.advance(secToNs(10));
	auto st = f.call("GetStatus");
	CHECK(st["ok"] == true);
	CHECK(st["remainingMs"] == 290000);
	CHECK(f.call("SkipToOvertime")["state"] == "TRANSITION_TO_OVERTIME");
	CHECK(f.call("GoLive")["state"] == "TRANSITION_TO_LIVE");
	CHECK(f.call("PauseIntro")["ok"] == false);
	CHECK(f.call("StopIntro")["state"] == "IDLE");
	CHECK(f.call("ResetIntro")["result"] == "ignored");
}

TEST_CASE("remote: profiles")
{
	Fixture f;
	auto r = f.call("GetProfiles");
	CHECK(r["profiles"].size() == 2u);
	CHECK(r["profiles"][1]["name"] == "Gaming");
	CHECK(f.call("SetActiveProfile", R"({"profileName":"Gaming"})")["activeProfile"] == "Gaming");
	auto bad = f.call("SetActiveProfile", R"({"profileName":"Unknown"})");
	CHECK(bad["ok"] == false);
	CHECK(bad["error"] == "Profile.Error.NotFound");
	CHECK(f.call("SetActiveProfile", "{}")["error"] == "Remote.Error.MissingProfileName");
	CHECK(f.call("SetActiveProfile", "garbage")["ok"] == false);
}

TEST_CASE("remote: status payload")
{
	ManualClock clock;
	IntroController c(clock);
	c.dispatch(Event::Start);
	const json j = json::parse(remote::statusJson(c.snapshot(), State::Ready, R"({"overtimeLoops":3})"));
	CHECK(j["state"] == "INTRO_RUNNING");
	CHECK(j["previousState"] == "READY");
	CHECK(j["stats"]["overtimeLoops"] == 3);
}
