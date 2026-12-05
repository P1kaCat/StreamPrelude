// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - process-wide plugin state shared by sources, dock, hotkeys
// and obs-websocket. Created in obs_module_load, destroyed in obs_module_unload.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <obs.h>
#include <util/platform.h>

#include "core/intro_controller.hpp"
#include "core/trigger_guard.hpp"
#include "profiles/profile_store.hpp"

namespace sp::obsbridge {

// Monotonic clock shared with the OBS video pipeline.
class ObsClock final : public IClock {
public:
	Nanos now() const override { return static_cast<Nanos>(os_gettime_ns()); }
};

// Live statistics gathered by the renderers (exposed in GetStatus and the dock).
struct RuntimeStats {
	std::uint64_t overtimeLoops = 0;
	std::uint64_t overtimeStallTicks = 0; // ticks where the loop was not playing
	std::uint64_t introResyncs = 0;
	std::int64_t lastIntroDriftMs = 0;
	std::string hwDecode = "unknown";
	// Audio actually received from each layer (see media::AudioPresence):
	// 0 unknown, 1 present, 2 no audio track. Peaks are 0..1 (pre-volume).
	int introAudio = 0, overtimeAudio = 0, musicAudio = 0;
	float introPeak = 0.0f, overtimePeak = 0.0f, musicPeak = 0.0f;
	float outputGainIntro = 0.0f, outputGainOvertime = 0.0f, outputGainMusic = 0.0f;
};

class PluginContext {
public:
	static void create();
	static void destroy();
	static PluginContext *instance(); // nullptr outside load/unload

	IntroController &controller() { return controller_; }

	// Profiles are touched from the UI, obs-websocket and the graphics thread.
	template<typename F> auto withProfiles(F &&f)
	{
		std::lock_guard lock(profilesMutex_);
		return f(profiles_);
	}

	void loadConfig();
	void saveConfig();
	// Pushes the active profile into the controller (deferred if running).
	void applyActiveProfile();

	// Intro duration reported by a renderer once the media is opened.
	void reportVideoDuration(const std::string &path, Nanos duration);
	Nanos knownVideoDuration(const std::string &path) const;

	// Renderer registry (graphics + UI threads).
	void registerRenderer(void *renderer);
	void unregisterRenderer(void *renderer);
	int rendererCount() const;
	// Exactly one active renderer outputs audio, to avoid doubled playback.
	bool claimAudio(void *renderer, bool active);
	// True for the audio owner, or for anyone while no source owns the audio.
	bool ownsAudio(void *renderer) const;

	RuntimeStats stats() const;
	void updateStats(const std::function<void(RuntimeStats &)> &fn);

	// Automation entry point: start the intro unless a duplicate trigger
	// fired recently or an intro is already in progress.
	void startFromTrigger(const char *reason);

	// Why the intro cannot start right now (no Stream Introduction source,
	// required media not selected or missing). Empty errorKey == can start.
	struct StartBlock {
		std::string errorKey; // locale key
		std::string detail;   // e.g. the missing path
	};
	StartBlock checkStart();
	// Manual start (dock button): no duplicate-trigger guard, same checks.
	// Returns the block reason, empty when the intro was started.
	StartBlock startManual();
	// Last start refusal (any caller), cleared by a successful start.
	StartBlock lastStartBlock() const;
	void clearStartBlock();

	std::string configPath(const char *file) const;

private:
	PluginContext();
	static void tickCallback(void *param, float seconds);

	ObsClock clock_;
	IntroController controller_;
	TriggerGuard triggerGuard_;

	mutable std::mutex profilesMutex_;
	ProfileStore profiles_;

	mutable std::mutex mutex_;
	std::map<std::string, Nanos> videoDurations_;
	std::vector<void *> renderers_;
	void *audioOwner_ = nullptr;
	RuntimeStats stats_;
	StartBlock lastStartBlock_;
};

std::string utf8PathToString(const std::filesystem::path &p);
std::filesystem::path pathFromUtf8(const std::string &s);
bool fileExistsUtf8(const std::string &path);

} // namespace sp::obsbridge
