// SPDX-License-Identifier: GPL-2.0-or-later
#include "websocket/remote_api.hpp"

#include <cassert>
#include <memory>
#include <string>
#include <vector>

#include <obs-module.h>
#include <plugin-support.h>

#include <obs-websocket-api.h>

#include <nlohmann/json.hpp>

#include "obs/plugin_context.hpp"
#include "websocket/remote_commands.hpp"

namespace sp::remote {

namespace {

obs_websocket_vendor g_vendor = nullptr;
int g_listenerId = 0;
std::unique_ptr<RemoteHost> g_host;
// Request type strings must outlive the registration.
std::vector<std::string> g_types;

std::string statsJson()
{
	auto *ctx = obsbridge::PluginContext::instance();
	if (!ctx)
		return {};
	const auto st = ctx->stats();
	nlohmann::json j{{"overtimeLoops", st.overtimeLoops},
			 {"overtimeStallTicks", st.overtimeStallTicks},
			 {"introResyncs", st.introResyncs},
			 {"lastIntroDriftMs", st.lastIntroDriftMs}};
	return j.dump();
}

void onRequest(obs_data_t *request, obs_data_t *response, void *priv)
{
	const auto *type = static_cast<const std::string *>(priv);
	const char *reqJson = request ? obs_data_get_json(request) : nullptr;
	const std::string out = handleRequest(*g_host, *type, reqJson ? reqJson : "{}");
	if (obs_data_t *parsed = obs_data_create_from_json(out.c_str())) {
		obs_data_apply(response, parsed);
		obs_data_release(parsed);
	}
}

void onStateChanged(const Snapshot &s, State previous)
{
	if (!g_vendor || s.state == previous)
		return;
	const std::string payload = statusJson(s, previous);
	if (obs_data_t *data = obs_data_create_from_json(payload.c_str())) {
		obs_websocket_vendor_emit_event(g_vendor, kStateChangedEvent, data);
		obs_data_release(data);
	}
}

} // namespace

void init()
{
	auto *ctx = obsbridge::PluginContext::instance();
	if (!ctx)
		return;
	g_vendor = obs_websocket_register_vendor(kVendorName);
	if (!g_vendor) {
		obs_log(LOG_INFO, "obs-websocket not available: remote control disabled");
		return;
	}

	g_host = std::make_unique<RemoteHost>();
	g_host->controller = &ctx->controller();
	g_host->start = [] {
		if (auto *c = obsbridge::PluginContext::instance())
			c->startFromTrigger("remote");
	};
	g_host->profileNames = [] {
		std::vector<std::string> names;
		if (auto *c = obsbridge::PluginContext::instance())
			c->withProfiles([&](ProfileStore &p) {
				for (const auto &pr : p.profiles())
					names.push_back(pr.name);
			});
		return names;
	};
	g_host->activeProfile = [] {
		auto *c = obsbridge::PluginContext::instance();
		return c ? c->withProfiles([](ProfileStore &p) { return p.activeName(); }) : std::string();
	};
	g_host->setActiveProfile = [](const std::string &name) -> std::string {
		auto *c = obsbridge::PluginContext::instance();
		if (!c)
			return "Remote.Error.Unavailable";
		const ProfileError e = c->withProfiles([&](ProfileStore &p) { return p.setActive(name); });
		if (e != ProfileError::None)
			return std::string(profileErrorKey(e));
		c->applyActiveProfile();
		c->saveConfig();
		return {};
	};
	g_host->statsJson = statsJson;

	g_types = requestTypes();
	for (const auto &t : g_types) {
		if (!obs_websocket_vendor_register_request(g_vendor, t.c_str(), onRequest,
							   const_cast<std::string *>(&t)))
			obs_log(LOG_WARNING, "Could not register obs-websocket request %s", t.c_str());
	}
	g_listenerId = ctx->controller().addListener(onStateChanged);
	obs_log(LOG_INFO, "obs-websocket vendor '%s' registered (%zu requests)", kVendorName, g_types.size());
}

void shutdown()
{
	if (auto *ctx = obsbridge::PluginContext::instance(); ctx && g_listenerId)
		ctx->controller().removeListener(g_listenerId);
	g_listenerId = 0;
	if (g_vendor) {
		for (const auto &t : g_types)
			obs_websocket_vendor_unregister_request(g_vendor, t.c_str());
	}
	g_vendor = nullptr;
	g_host.reset();
}

} // namespace sp::remote
