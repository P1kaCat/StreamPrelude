// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - playback layers built on OBS's own native sources.
//
// Decision: video decoding is delegated to private instances of OBS's
// "ffmpeg_source" (Media Source). This reuses OBS's FFmpeg pipeline with
// hardware decoding (D3D11VA/NVDEC/VideoToolbox/VAAPI as OBS supports) and
// its automatic software fallback, without redistributing FFmpeg or adding a
// second decoder in the process. See docs/ARCHITECTURE.md.
#pragma once

#include <cstdint>
#include <string>

#include <obs.h>

namespace sp::media {

enum class Readiness {
	Empty,   // no file configured
	Missing, // file does not exist
	Loading, // opening / buffering
	Ready,   // first frame available (or audio-only file opened)
	Failed,  // decoder error
};

struct MediaConfig {
	std::string path;
	bool looping = false;
	bool clearOnEnd = true;
	int speedPercent = 100;
	bool hardwareDecoding = true;

	bool operator==(const MediaConfig &o) const
	{
		return path == o.path && looping == o.looping && clearOnEnd == o.clearOnEnd &&
		       speedPercent == o.speedPercent && hardwareDecoding == o.hardwareDecoding;
	}
	bool operator!=(const MediaConfig &o) const { return !(*this == o); }
};

// A private ffmpeg_source child. The child is created once and lives as long
// as the layer, so its pointer can be read lock-free from the audio thread.
class MediaLayer {
public:
	MediaLayer(obs_source_t *parent, const char *role);
	~MediaLayer();
	MediaLayer(const MediaLayer &) = delete;
	MediaLayer &operator=(const MediaLayer &) = delete;

	// Returns true if the media was (re)opened.
	bool configure(const MediaConfig &cfg);
	const MediaConfig &config() const { return cfg_; }

	obs_source_t *source() const { return child_; }
	Readiness readiness() const;
	bool hasFile() const { return !cfg_.path.empty(); }

	void play();
	void pause();
	void restart();
	void stop();
	void seekMs(std::int64_t ms);
	std::int64_t timeMs() const;
	std::int64_t durationMs() const;
	enum obs_media_state state() const;
	bool hasVideoFrame() const;

private:
	obs_source_t *parent_ = nullptr;
	obs_source_t *child_ = nullptr;
	MediaConfig cfg_{};
	bool configured_ = false;
};

// A private image_source child (overtime "static image" mode).
class ImageLayer {
public:
	ImageLayer(obs_source_t *parent, const char *role);
	~ImageLayer();
	ImageLayer(const ImageLayer &) = delete;
	ImageLayer &operator=(const ImageLayer &) = delete;

	void configure(const std::string &path);
	obs_source_t *source() const { return child_; }
	Readiness readiness() const;

private:
	obs_source_t *parent_ = nullptr;
	obs_source_t *child_ = nullptr;
	std::string path_;
	bool configured_ = false;
};

} // namespace sp::media
