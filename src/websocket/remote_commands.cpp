// SPDX-License-Identifier: GPL-2.0-or-later
#include "websocket/remote_commands.hpp"

#include <nlohmann/json.hpp>

namespace sp::remote {

using nlohmann::json;

std::vector<std::string> requestTypes()
{
	return {"StartIntro", "PauseIntro",  "ResumeIntro", "ResetIntro",       "SkipToOvertime",
		"GoLive",     "StopIntro",   "GetStatus",   "GetProfiles",      "SetActiveProfile"};
}

namespace {

const char *statusName(CommandStatus s)
{
	switch (s) {
	case CommandStatus::Accepted:
		return "accepted";
	case CommandStatus::Ignored:
		return "ignored";
	default:
		return "rejected";
	}
}

json statusObject(const Snapshot &s, State previous)
{
	return json{{"state", std::string(toString(s.state))},
		    {"previousState", std::string(toString(previous))},
		    {"profile", s.profile.name},
		    {"runId", s.runId},
		    {"countdownTotalMs", nsToMs(s.countdownTotal)},
		    {"remainingMs", nsToMs(s.remaining)},
		    {"elapsedMs", nsToMs(s.elapsed)},
		    {"overtimeMs", nsToMs(s.overtimeElapsed)},
		    {"countdownExpired", s.countdownExpired},
		    {"introProgress", s.introProgress},
		    {"profileChangePending", s.profileChangePending},
		    {"error", s.errorKey},
		    {"errorDetail", s.errorDetail},
		    {"warning", s.warningKey},
		    {"warningDetail", s.warningDetail}};
}

} // namespace

std::string statusJson(const Snapshot &s, State previous, const std::string &statsJson)
{
	json j = statusObject(s, previous);
	if (!statsJson.empty()) {
		json stats = json::parse(statsJson, nullptr, false);
		if (!stats.is_discarded())
			j["stats"] = std::move(stats);
	}
	return j.dump();
}

std::string handleRequest(RemoteHost &host, const std::string &type, const std::string &requestJson)
{
	json resp;
	try {
		if (!host.controller) {
			resp = {{"ok", false}, {"error", "Remote.Error.Unavailable"}};
			return resp.dump();
		}
		IntroController &c = *host.controller;

		if (type == "GetStatus") {
			const Snapshot s = c.snapshot();
			resp = json::parse(statusJson(s, s.state, host.statsJson ? host.statsJson() : std::string()));
			resp["ok"] = true;
			return resp.dump();
		}
		if (type == "GetProfiles") {
			// Array of objects: obs_data (used by obs-websocket) cannot carry
			// arrays of plain strings.
			json list = json::array();
			if (host.profileNames)
				for (const auto &n : host.profileNames())
					list.push_back(json{{"name", n}});
			resp = {{"ok", true},
				{"profiles", std::move(list)},
				{"activeProfile", host.activeProfile ? host.activeProfile() : std::string()}};
			return resp.dump();
		}
		if (type == "SetActiveProfile") {
			json req = json::parse(requestJson.empty() ? "{}" : requestJson, nullptr, false);
			std::string name;
			if (req.is_object() && req.contains("profileName") && req["profileName"].is_string())
				name = req["profileName"].get<std::string>();
			if (name.empty()) {
				resp = {{"ok", false}, {"error", "Remote.Error.MissingProfileName"}};
				return resp.dump();
			}
			const std::string err = host.setActiveProfile ? host.setActiveProfile(name)
								      : std::string("Remote.Error.Unavailable");
			resp = {{"ok", err.empty()}, {"activeProfile", host.activeProfile ? host.activeProfile() : std::string()}};
			if (!err.empty())
				resp["error"] = err;
			resp["profileChangePending"] = c.snapshot().profileChangePending;
			return resp.dump();
		}

		const auto ev = commandFromString(type);
		if (!ev) {
			resp = {{"ok", false}, {"error", "Remote.Error.UnknownRequest"}};
			return resp.dump();
		}
		const State before = c.state();
		CommandStatus status;
		if (*ev == Event::Start && host.start) {
			host.start();
			status = c.state() != before ? CommandStatus::Accepted : CommandStatus::Ignored;
		} else {
			status = c.dispatch(*ev).status;
		}
		resp = {{"ok", status != CommandStatus::Rejected},
			{"result", statusName(status)},
			{"state", std::string(toString(c.state()))}};
		return resp.dump();
	} catch (const std::exception &) {
		resp = {{"ok", false}, {"error", "Remote.Error.Internal"}};
		return resp.dump();
	}
}

} // namespace sp::remote
