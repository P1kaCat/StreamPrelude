// SPDX-License-Identifier: GPL-2.0-or-later
#include "obs/plugin_context.hpp"

#include <algorithm>
#include <filesystem>

#include <obs-module.h>
#include <plugin-support.h>

namespace sp::obsbridge {

namespace {
PluginContext *g_instance = nullptr;
}

std::filesystem::path pathFromUtf8(const std::string &s)
{
	// Paths coming from OBS/Qt are UTF-8; on Windows std::filesystem::path
	// would otherwise interpret narrow strings in the ANSI code page.
	std::u8string u8(s.begin(), s.end());
	return std::filesystem::path(u8);
}

std::string utf8PathToString(const std::filesystem::path &p)
{
	const std::u8string u8 = p.u8string();
	return std::string(u8.begin(), u8.end());
}

bool fileExistsUtf8(const std::string &path)
{
	if (path.empty())
		return false;
	std::error_code ec;
	return std::filesystem::is_regular_file(pathFromUtf8(path), ec);
}

void PluginContext::create()
{
	if (!g_instance)
		g_instance = new PluginContext();
}

void PluginContext::destroy()
{
	if (!g_instance)
		return;
	obs_remove_tick_callback(&PluginContext::tickCallback, g_instance);
	g_instance->controller_.dispatch(Event::Stop);
	delete g_instance;
	g_instance = nullptr;
}

PluginContext *PluginContext::instance()
{
	return g_instance;
}

PluginContext::PluginContext() : controller_(clock_)
{
	controller_.setPreloadParticipantsProvider([this] { return rendererCount(); });
	controller_.setPreloadTimeout(secToNs(8));
	controller_.setLiveTransitionTimeout(secToNs(5));
	// Driven once per rendered frame on the graphics thread. The controller
	// computes time from a monotonic reference, so the tick frequency only
	// affects how quickly boundaries are *noticed*, never the countdown value.
	obs_add_tick_callback(&PluginContext::tickCallback, this);
}

void PluginContext::tickCallback(void *param, float)
{
	static_cast<PluginContext *>(param)->controller_.tick();
}

std::string PluginContext::configPath(const char *file) const
{
	char *p = obs_module_config_path(file);
	std::string out = p ? p : "";
	bfree(p);
	return out;
}

void PluginContext::loadConfig()
{
	const std::string path = configPath("profiles.json");
	ProfileError err;
	{
		std::lock_guard lock(profilesMutex_);
		err = profiles_.load(pathFromUtf8(path));
	}
	if (err == ProfileError::IoError && !fileExistsUtf8(path)) {
		obs_log(LOG_INFO, "No profile file yet, using defaults (%s)", path.c_str());
	} else if (err != ProfileError::None) {
		obs_log(LOG_WARNING, "Could not load profiles (%s): %s", path.c_str(),
			std::string(profileErrorKey(err)).c_str());
	}
	applyActiveProfile();
}

void PluginContext::saveConfig()
{
	const std::string path = configPath("profiles.json");
	ProfileError err;
	{
		std::lock_guard lock(profilesMutex_);
		err = profiles_.save(pathFromUtf8(path));
	}
	if (err != ProfileError::None)
		obs_log(LOG_ERROR, "Could not save profiles to %s", path.c_str());
}

void PluginContext::applyActiveProfile()
{
	Profile p = withProfiles([](ProfileStore &s) { return s.active(); });
	controller_.setProfile(p, knownVideoDuration(p.introVideoPath));
}

void PluginContext::reportVideoDuration(const std::string &path, Nanos duration)
{
	{
		std::lock_guard lock(mutex_);
		auto it = videoDurations_.find(path);
		if (it != videoDurations_.end() && it->second == duration)
			return;
		videoDurations_[path] = duration;
	}
	const std::string active = withProfiles([](ProfileStore &s) { return s.active().introVideoPath; });
	if (active == path)
		applyActiveProfile();
}

Nanos PluginContext::knownVideoDuration(const std::string &path) const
{
	std::lock_guard lock(mutex_);
	auto it = videoDurations_.find(path);
	return it == videoDurations_.end() ? 0 : it->second;
}

void PluginContext::registerRenderer(void *renderer)
{
	std::lock_guard lock(mutex_);
	if (std::find(renderers_.begin(), renderers_.end(), renderer) == renderers_.end())
		renderers_.push_back(renderer);
}

void PluginContext::unregisterRenderer(void *renderer)
{
	std::lock_guard lock(mutex_);
	renderers_.erase(std::remove(renderers_.begin(), renderers_.end(), renderer), renderers_.end());
	if (audioOwner_ == renderer)
		audioOwner_ = nullptr;
}

int PluginContext::rendererCount() const
{
	std::lock_guard lock(mutex_);
	return static_cast<int>(renderers_.size());
}

bool PluginContext::claimAudio(void *renderer, bool active)
{
	std::lock_guard lock(mutex_);
	if (!active) {
		if (audioOwner_ == renderer)
			audioOwner_ = nullptr;
		return false;
	}
	if (!audioOwner_)
		audioOwner_ = renderer;
	return audioOwner_ == renderer;
}

bool PluginContext::ownsAudio(void *renderer) const
{
	std::lock_guard lock(mutex_);
	return audioOwner_ == renderer || audioOwner_ == nullptr;
}

RuntimeStats PluginContext::stats() const
{
	std::lock_guard lock(mutex_);
	return stats_;
}

void PluginContext::updateStats(const std::function<void(RuntimeStats &)> &fn)
{
	std::lock_guard lock(mutex_);
	fn(stats_);
}

void PluginContext::startFromTrigger(const char *reason)
{
	const State s = controller_.state();
	if (s != State::Idle && s != State::Completed && s != State::Error && s != State::Ready)
		return;
	if (!triggerGuard_.tryFire(clock_.now())) {
		obs_log(LOG_INFO, "Trigger '%s' ignored (duplicate)", reason);
		return;
	}
	const StartBlock block = checkStart();
	if (!block.errorKey.empty()) {
		obs_log(LOG_WARNING, "Trigger '%s': intro not started (%s %s)", reason, block.errorKey.c_str(),
			block.detail.c_str());
		std::lock_guard lock(mutex_);
		lastStartBlock_ = block;
		return;
	}
	clearStartBlock();
	obs_log(LOG_INFO, "Intro started by trigger '%s'", reason);
	controller_.dispatch(Event::Start);
}

PluginContext::StartBlock PluginContext::checkStart()
{
	if (rendererCount() == 0)
		return {"Error.NoIntroSource", {}};

	const Profile p = withProfiles([](ProfileStore &store) { return store.active(); });

	if (p.introVideoPath.empty())
		return {"Error.IntroNotConfigured", {}};
	if (!fileExistsUtf8(p.introVideoPath))
		return {"Error.IntroFileMissing", p.introVideoPath};

	switch (p.overtime.mode) {
	case OvertimeMode::VideoLoop:
		if (p.overtime.videoPath.empty())
			return {"Error.OvertimeNotConfigured", {}};
		if (!fileExistsUtf8(p.overtime.videoPath))
			return {"Error.OvertimeFileMissing", p.overtime.videoPath};
		break;
	case OvertimeMode::StaticImage:
		if (p.overtime.imagePath.empty())
			return {"Error.OvertimeImageNotConfigured", {}};
		if (!fileExistsUtf8(p.overtime.imagePath))
			return {"Error.OvertimeImageMissing", p.overtime.imagePath};
		break;
	case OvertimeMode::SolidColor:     // no media needed
	case OvertimeMode::LastIntroFrame: // uses the intro video
	case OvertimeMode::ExistingSource: // missing source = runtime warning, not a blocker
		break;
	}

	const bool useMusic = p.audio.mode == AudioSourceMode::ExternalMusic || p.audio.mode == AudioSourceMode::Mix;
	if (useMusic && !p.audio.musicPath.empty() && !fileExistsUtf8(p.audio.musicPath))
		return {"Error.MusicFileMissing", p.audio.musicPath};
	return {};
}

PluginContext::StartBlock PluginContext::startManual()
{
	StartBlock block = checkStart();
	if (!block.errorKey.empty()) {
		obs_log(LOG_WARNING, "Intro not started (%s %s)", block.errorKey.c_str(), block.detail.c_str());
		std::lock_guard lock(mutex_);
		lastStartBlock_ = block;
		return block;
	}
	clearStartBlock();
	controller_.dispatch(Event::Start);
	return {};
}

PluginContext::StartBlock PluginContext::lastStartBlock() const
{
	std::lock_guard lock(mutex_);
	return lastStartBlock_;
}

void PluginContext::clearStartBlock()
{
	std::lock_guard lock(mutex_);
	lastStartBlock_ = {};
}

} // namespace sp::obsbridge
