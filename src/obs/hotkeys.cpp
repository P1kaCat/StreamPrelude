// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - native OBS frontend hotkeys for every intro command.
#include "obs/hotkeys.hpp"

#include <array>
#include <string>

#include <obs-module.h>
#include <plugin-support.h>

#include "obs/plugin_context.hpp"

namespace sp::obsbridge {

namespace {

struct HotkeyDef {
	const char *name;     // stable id, also the JSON key
	const char *labelKey; // locale key
	Event command;
	obs_hotkey_id id = OBS_INVALID_HOTKEY_ID;
};

std::array<HotkeyDef, 7> g_hotkeys{{
	{"streamprelude.start", "Hotkey.Start", Event::Start},
	{"streamprelude.pause", "Hotkey.Pause", Event::Pause},
	{"streamprelude.resume", "Hotkey.Resume", Event::Resume},
	{"streamprelude.reset", "Hotkey.Reset", Event::Reset},
	{"streamprelude.skip", "Hotkey.SkipToOvertime", Event::SkipToOvertime},
	{"streamprelude.golive", "Hotkey.GoLive", Event::GoLive},
	{"streamprelude.stop", "Hotkey.Stop", Event::Stop},
}};

void onHotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed)
		return;
	auto *def = static_cast<HotkeyDef *>(data);
	if (auto *ctx = PluginContext::instance()) {
		if (def->command == Event::Start)
			ctx->startFromTrigger("hotkey");
		else
			ctx->controller().dispatch(def->command);
	}
}

std::string hotkeyFile()
{
	char *p = obs_module_config_path("hotkeys.json");
	std::string s = p ? p : "";
	bfree(p);
	return s;
}

} // namespace

void hotkeysRegister()
{
	const std::string file = hotkeyFile();
	obs_data_t *saved = obs_data_create_from_json_file_safe(file.c_str(), "bak");
	for (auto &h : g_hotkeys) {
		h.id = obs_hotkey_register_frontend(h.name, obs_module_text(h.labelKey), onHotkey, &h);
		if (saved) {
			obs_data_array_t *arr = obs_data_get_array(saved, h.name);
			obs_hotkey_load(h.id, arr);
			obs_data_array_release(arr);
		}
	}
	obs_data_release(saved);
}

void hotkeysSave()
{
	obs_data_t *data = obs_data_create();
	for (auto &h : g_hotkeys) {
		if (h.id == OBS_INVALID_HOTKEY_ID)
			continue;
		obs_data_array_t *arr = obs_hotkey_save(h.id);
		obs_data_set_array(data, h.name, arr);
		obs_data_array_release(arr);
	}
	const std::string file = hotkeyFile();
	if (!obs_data_save_json_safe(data, file.c_str(), "tmp", "bak"))
		obs_log(LOG_WARNING, "Could not save hotkeys to %s", file.c_str());
	obs_data_release(data);
}

void hotkeysUnregister()
{
	for (auto &h : g_hotkeys) {
		if (h.id != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_unregister(h.id);
		h.id = OBS_INVALID_HOTKEY_ID;
	}
}

} // namespace sp::obsbridge
