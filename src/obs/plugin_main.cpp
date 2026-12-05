// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - OBS module entry points.
#include <obs-module.h>
#include <plugin-support.h>

#include "obs/frontend_bridge.hpp"
#include "obs/hotkeys.hpp"
#include "obs/intro_source.hpp"
#include "obs/plugin_context.hpp"
#include "ui/prelude_dock.hpp"
#include "websocket/remote_api.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("streamprelude", "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "StreamPrelude";
}

bool obs_module_load(void)
{
	using namespace sp::obsbridge;
	PluginContext::create();
	PluginContext::instance()->loadConfig();
	registerSources();
	hotkeysRegister();
	frontendInit();
	sp::ui::registerDock();
	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	// obs-websocket registers its proc handlers during its own load.
	sp::remote::init();
}

void obs_module_unload(void)
{
	using namespace sp::obsbridge;
	sp::remote::shutdown();
	if (auto *ctx = PluginContext::instance())
		ctx->saveConfig();
	// Hotkeys are saved and unregistered on OBS_FRONTEND_EVENT_EXIT, while the
	// hotkey subsystem is guaranteed to still be alive.
	frontendShutdown();
	PluginContext::destroy();
	obs_log(LOG_INFO, "plugin unloaded");
}
