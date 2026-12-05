// SPDX-License-Identifier: GPL-2.0-or-later
#include "obs/frontend_bridge.hpp"

#include <atomic>
#include <cstring>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "obs/hotkeys.hpp"
#include "obs/intro_source.hpp"
#include "obs/plugin_context.hpp"

namespace sp::obsbridge {

namespace {

int g_listenerId = 0;
// UI-thread state for the go-live scene switch.
bool g_awaitingLive = false;
std::string g_liveScene;
obs_source_t *g_savedTransition = nullptr; // strong ref while overridden
int g_savedDuration = 0;

const char *transitionTypeId(LiveTransition t)
{
	switch (t) {
	case LiveTransition::Cut:
		return "cut_transition";
	case LiveTransition::Fade:
		return "fade_transition";
	case LiveTransition::FadeToBlack:
		return "fade_to_color_transition";
	default:
		return nullptr;
	}
}

std::string currentProgramSceneName()
{
	std::string name;
	if (obs_source_t *cur = obs_frontend_get_current_scene()) {
		name = obs_source_get_name(cur);
		obs_source_release(cur);
	}
	return name;
}

void restoreTransition()
{
	if (!g_savedTransition)
		return;
	obs_frontend_set_current_transition(g_savedTransition);
	obs_frontend_set_transition_duration(g_savedDuration);
	obs_source_release(g_savedTransition);
	g_savedTransition = nullptr;
}

void finishLive(bool ok, const char *warningKey = nullptr, const std::string &detail = {})
{
	g_awaitingLive = false;
	if (auto *ctx = PluginContext::instance())
		ctx->controller().reportLiveTransitionResult(ok, warningKey ? warningKey : "", detail);
}

// Runs on the UI thread (queued from the controller listener).
void goLiveTask(void *)
{
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	const Snapshot snap = ctx->controller().snapshot();
	if (snap.state != State::TransitionToLive)
		return;

	const std::string &dest = snap.profile.destinationScene;
	if (dest.empty()) {
		finishLive(false, "Warning.DestinationSceneNotSet");
		return;
	}
	obs_source_t *scene = obs_get_source_by_name(dest.c_str());
	if (!scene || !obs_scene_from_source(scene)) {
		obs_source_release(scene);
		obs_log(LOG_WARNING, "Destination scene '%s' not found; staying in overtime", dest.c_str());
		finishLive(false, "Warning.DestinationSceneMissing", dest);
		return;
	}
	if (currentProgramSceneName() == dest) {
		obs_source_release(scene);
		finishLive(true);
		return;
	}

	// Optional transition override, restored once the switch completed.
	if (const char *typeId = transitionTypeId(snap.profile.transitions.toLive)) {
		struct obs_frontend_source_list list = {};
		obs_frontend_get_transitions(&list);
		obs_source_t *wanted = nullptr;
		for (size_t i = 0; i < list.sources.num; ++i) {
			const char *id = obs_source_get_unversioned_id(list.sources.array[i]);
			if (id && std::strcmp(id, typeId) == 0) {
				wanted = list.sources.array[i];
				break;
			}
		}
		if (wanted) {
			restoreTransition();
			g_savedTransition = obs_frontend_get_current_transition();
			g_savedDuration = obs_frontend_get_transition_duration();
			obs_frontend_set_current_transition(wanted);
			obs_frontend_set_transition_duration(static_cast<int>(nsToMs(snap.profile.transitions.toLiveDuration)));
		} else {
			obs_log(LOG_INFO, "Transition '%s' not available, using the current OBS transition", typeId);
		}
		obs_frontend_source_list_free(&list);
	}

	g_awaitingLive = true;
	g_liveScene = dest;
	if (obs_frontend_preview_program_mode_active()) {
		obs_frontend_set_current_preview_scene(scene);
		obs_frontend_preview_program_trigger_transition();
	} else {
		obs_frontend_set_current_scene(scene);
	}
	obs_source_release(scene);
}

void restoreTask(void *)
{
	restoreTransition();
}

void onControllerChange(const Snapshot &s, State previous)
{
	if (s.state == State::TransitionToLive && previous != State::TransitionToLive)
		obs_queue_task(OBS_TASK_UI, goLiveTask, nullptr, false);
	if (previous == State::TransitionToLive && s.state != State::TransitionToLive)
		obs_queue_task(OBS_TASK_UI, restoreTask, nullptr, false);
}

void onFrontendEvent(enum obs_frontend_event event, void *)
{
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED: {
		const bool on = ctx->withProfiles([](ProfileStore &p) { return p.active().triggers.onStreamStart; });
		if (on)
			ctx->startFromTrigger("streaming-started");
		break;
	}
	case OBS_FRONTEND_EVENT_SCENE_CHANGED: {
		// Program scene changed (in Studio Mode this fires only on transition
		// to Program, never for a preview selection).
		const std::string name = currentProgramSceneName();
		if (g_awaitingLive && name == g_liveScene) {
			const auto t = ctx->controller().snapshot().profile.transitions.toLive;
			if (t == LiveTransition::Cut)
				finishLive(true);
		}
		const TriggerSettings trig = ctx->withProfiles([](ProfileStore &p) { return p.active().triggers; });
		if (trig.onIntroSceneActivated && !trig.introSceneName.empty() && name == trig.introSceneName) {
			if (obs_frontend_preview_program_mode_active() && !trig.studioModeTriggerOnProgram)
				break;
			ctx->startFromTrigger("intro-scene-activated");
		}
		break;
	}
	case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
		if (g_awaitingLive && currentProgramSceneName() == g_liveScene)
			finishLive(true);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		// Sources are about to be destroyed: stop cleanly first.
		g_awaitingLive = false;
		ctx->controller().dispatch(Event::Stop);
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		g_awaitingLive = false;
		ctx->controller().dispatch(Event::Stop);
		restoreTransition();
		ctx->saveConfig();
		hotkeysSave();
		hotkeysUnregister();
		break;
	default:
		break;
	}
}

} // namespace

void frontendInit()
{
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	if (auto *ctx = PluginContext::instance())
		g_listenerId = ctx->controller().addListener(onControllerChange);
}

void frontendShutdown()
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
	if (auto *ctx = PluginContext::instance(); ctx && g_listenerId)
		ctx->controller().removeListener(g_listenerId);
	g_listenerId = 0;
	if (g_savedTransition) {
		obs_source_release(g_savedTransition);
		g_savedTransition = nullptr;
	}
}

std::vector<std::string> sceneNames()
{
	std::vector<std::string> out;
	char **names = obs_frontend_get_scene_names();
	if (!names)
		return out;
	for (char **n = names; *n; ++n)
		out.emplace_back(*n);
	bfree(names);
	return out;
}

std::vector<std::string> sourceNamesForOvertime()
{
	std::vector<std::string> out;
	auto cb = [](void *param, obs_source_t *src) {
		const char *id = obs_source_get_unversioned_id(src);
		if (id && (std::strcmp(id, kIntroSourceId) == 0 || std::strcmp(id, kCountdownSourceId) == 0))
			return true;
		if ((obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO) == 0)
			return true;
		static_cast<std::vector<std::string> *>(param)->emplace_back(obs_source_get_name(src));
		return true;
	};
	obs_enum_sources(cb, &out);
	return out;
}

void openPreviewProjector()
{
	std::string name;
	auto cb = [](void *param, obs_source_t *src) {
		const char *id = obs_source_get_unversioned_id(src);
		if (id && std::strcmp(id, kIntroSourceId) == 0) {
			*static_cast<std::string *>(param) = obs_source_get_name(src);
			return false;
		}
		return true;
	};
	obs_enum_sources(cb, &name);
	if (!name.empty())
		obs_frontend_open_projector("Source", -1, nullptr, name.c_str());
}

} // namespace sp::obsbridge
