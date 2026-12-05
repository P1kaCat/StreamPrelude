// SPDX-License-Identifier: GPL-2.0-or-later
#include "media/media_layer.hpp"

#include <string>

#include "obs/plugin_context.hpp"

namespace sp::media {

namespace {

obs_source_t *createChild(obs_source_t *parent, const char *id, const char *role)
{
	const std::string name = std::string("streamprelude-") + role + "-" + obs_source_get_name(parent);
	obs_source_t *child = obs_source_create_private(id, name.c_str(), nullptr);
	if (child)
		obs_source_add_active_child(parent, child);
	return child;
}

void releaseChild(obs_source_t *parent, obs_source_t *&child)
{
	if (!child)
		return;
	obs_source_remove_active_child(parent, child);
	obs_source_release(child);
	child = nullptr;
}

} // namespace

// ----------------------------------------------------------- MediaLayer ---

MediaLayer::MediaLayer(obs_source_t *parent, const char *role) : parent_(parent)
{
	child_ = createChild(parent, "ffmpeg_source", role);
}

MediaLayer::~MediaLayer()
{
	releaseChild(parent_, child_);
}

bool MediaLayer::configure(const MediaConfig &cfg)
{
	if (!child_ || (configured_ && cfg == cfg_))
		return false;
	cfg_ = cfg;
	configured_ = true;

	obs_data_t *s = obs_data_create();
	obs_data_set_bool(s, "is_local_file", true);
	obs_data_set_string(s, "local_file", cfg.path.c_str());
	obs_data_set_bool(s, "looping", cfg.looping);
	// Playback is driven by StreamPrelude, never by scene visibility.
	obs_data_set_bool(s, "restart_on_activate", false);
	// Keep the file open while hidden so it is preloaded and ready.
	obs_data_set_bool(s, "close_when_inactive", false);
	obs_data_set_bool(s, "clear_on_media_end", cfg.clearOnEnd);
	obs_data_set_bool(s, "hw_decode", cfg.hardwareDecoding);
	obs_data_set_int(s, "speed_percent", cfg.speedPercent);
	obs_source_update(child_, s);
	obs_data_release(s);
	return true;
}

Readiness MediaLayer::readiness() const
{
	if (!child_ || cfg_.path.empty())
		return Readiness::Empty;
	if (!obsbridge::fileExistsUtf8(cfg_.path))
		return Readiness::Missing;
	switch (obs_source_media_get_state(child_)) {
	case OBS_MEDIA_STATE_ERROR:
		return Readiness::Failed;
	case OBS_MEDIA_STATE_PLAYING:
	case OBS_MEDIA_STATE_PAUSED:
	case OBS_MEDIA_STATE_ENDED:
		return obs_source_media_get_duration(child_) > 0 || hasVideoFrame() ? Readiness::Ready
										 : Readiness::Loading;
	default:
		return Readiness::Loading;
	}
}

bool MediaLayer::hasVideoFrame() const
{
	return child_ && obs_source_get_width(child_) > 0 && obs_source_get_height(child_) > 0;
}

void MediaLayer::play()
{
	if (child_ && hasFile() && obs_source_media_get_state(child_) != OBS_MEDIA_STATE_PLAYING)
		obs_source_media_play_pause(child_, false);
}

void MediaLayer::pause()
{
	if (child_ && hasFile() && obs_source_media_get_state(child_) == OBS_MEDIA_STATE_PLAYING)
		obs_source_media_play_pause(child_, true);
}

void MediaLayer::restart()
{
	if (child_ && hasFile())
		obs_source_media_restart(child_);
}

void MediaLayer::stop()
{
	if (child_ && hasFile())
		obs_source_media_stop(child_);
}

void MediaLayer::seekMs(std::int64_t ms)
{
	if (child_ && hasFile())
		obs_source_media_set_time(child_, ms < 0 ? 0 : ms);
}

std::int64_t MediaLayer::timeMs() const
{
	return child_ ? obs_source_media_get_time(child_) : 0;
}

std::int64_t MediaLayer::durationMs() const
{
	return child_ ? obs_source_media_get_duration(child_) : 0;
}

enum obs_media_state MediaLayer::state() const
{
	return child_ ? obs_source_media_get_state(child_) : OBS_MEDIA_STATE_NONE;
}

// ----------------------------------------------------------- ImageLayer ---

ImageLayer::ImageLayer(obs_source_t *parent, const char *role) : parent_(parent)
{
	child_ = createChild(parent, "image_source", role);
}

ImageLayer::~ImageLayer()
{
	releaseChild(parent_, child_);
}

void ImageLayer::configure(const std::string &path)
{
	if (!child_ || (configured_ && path == path_))
		return;
	path_ = path;
	configured_ = true;
	obs_data_t *s = obs_data_create();
	obs_data_set_string(s, "file", path.c_str());
	obs_data_set_bool(s, "unload", false);
	obs_source_update(child_, s);
	obs_data_release(s);
}

Readiness ImageLayer::readiness() const
{
	if (!child_ || path_.empty())
		return Readiness::Empty;
	if (!obsbridge::fileExistsUtf8(path_))
		return Readiness::Missing;
	return obs_source_get_width(child_) > 0 ? Readiness::Ready : Readiness::Loading;
}

} // namespace sp::media
