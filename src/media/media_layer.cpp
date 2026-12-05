// SPDX-License-Identifier: GPL-2.0-or-later
#include "media/media_layer.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <util/platform.h>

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
	if (child_)
		obs_source_add_audio_capture_callback(child_, &MediaLayer::onAudio, this);
}

MediaLayer::~MediaLayer()
{
	if (child_)
		obs_source_remove_audio_capture_callback(child_, &MediaLayer::onAudio, this);
	releaseChild(parent_, child_);
}

void MediaLayer::onAudio(void *param, obs_source_t *, const struct audio_data *audio, bool)
{
	auto *self = static_cast<MediaLayer *>(param);
	if (!audio || audio->frames == 0)
		return;
	self->lastAudioNs_.store(os_gettime_ns());
	// Captured data is float planar (the OBS output format).
	float peak = 0.0f;
	const size_t channels = std::min<size_t>(audio_output_get_channels(obs_get_audio()), MAX_AV_PLANES);
	for (size_t ch = 0; ch < channels; ++ch) {
		const auto *samples = reinterpret_cast<const float *>(audio->data[ch]);
		if (!samples)
			break;
		for (uint32_t i = 0; i < audio->frames; ++i)
			peak = std::max(peak, std::fabs(samples[i]));
	}
	float prev = self->peak_.load();
	while (peak > prev && !self->peak_.compare_exchange_weak(prev, peak)) {
	}
}

void MediaLayer::setGain(float gain)
{
	gain = std::clamp(gain, 0.0f, 1.0f);
	if (!child_ || std::fabs(gain - gain_) < 0.0005f)
		return;
	gain_ = gain;
	obs_source_set_volume(child_, gain);
}

void MediaLayer::setMonitoring(bool on)
{
	if (!child_ || monitoring_ == static_cast<int>(on))
		return;
	monitoring_ = static_cast<int>(on);
	obs_source_set_monitoring_type(child_, on ? OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT : OBS_MONITORING_TYPE_NONE);
}

void MediaLayer::setTracks(std::uint32_t mask)
{
	if (!child_ || mask == tracks_)
		return;
	tracks_ = mask;
	obs_source_set_audio_mixers(child_, mask);
}

void MediaLayer::updateAudioPresence(std::uint64_t nowNs)
{
	if (!child_ || !hasFile()) {
		presence_ = AudioPresence::Unknown;
		playingSinceNs_ = 0;
		return;
	}
	if (lastAudioNs_.load() > openedAtNs_) {
		presence_ = AudioPresence::Present;
		return;
	}
	if (obs_source_media_get_state(child_) != OBS_MEDIA_STATE_PLAYING) {
		playingSinceNs_ = 0;
		return;
	}
	if (playingSinceNs_ == 0)
		playingSinceNs_ = nowNs;
	// FFmpeg delivers audio within a few hundred ms of playback start.
	if (nowNs - playingSinceNs_ > 3000000000ULL)
		presence_ = AudioPresence::Absent;
}

bool MediaLayer::configure(const MediaConfig &cfg)
{
	if (!child_ || (configured_ && cfg == cfg_))
		return false;
	if (cfg.path != cfg_.path) {
		openedAtNs_ = os_gettime_ns();
		playingSinceNs_ = 0;
		presence_ = AudioPresence::Unknown;
	}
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
