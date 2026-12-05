// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - playback layers built on OBS's own native sources.
//
// Decision: video decoding is delegated to private instances of OBS's
// "ffmpeg_source" (Media Source). This reuses OBS's FFmpeg pipeline with
// hardware decoding (D3D11VA/NVDEC/VideoToolbox/VAAPI as OBS supports) and
// its automatic software fallback, without redistributing FFmpeg or adding a
// second decoder in the process. See docs/ARCHITECTURE.md.
#pragma once

#include <atomic>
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

// Whether a media file actually delivers audio to libobs.
enum class AudioPresence {
	Unknown, // not played long enough to tell
	Present, // audio samples received since the file was opened
	Absent,  // played for a while without any audio sample: no audio track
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

	// --- audio (graphics thread unless noted) ---
	// Linear gain applied by libobs to the child's audio (volume).
	void setGain(float gain);
	// Hear this layer on the OBS monitoring device (and keep it in the output).
	void setMonitoring(bool on);
	// Tracks (bit i = track i+1) this layer is mixed into.
	void setTracks(std::uint32_t mask);
	// Call once per tick; updates audioPresence().
	void updateAudioPresence(std::uint64_t nowNs);
	AudioPresence audioPresence() const { return presence_; }
	// Peak sample magnitude received since the last call (0..1, pre-volume).
	float takePeak() { return peak_.exchange(0.0f); }

private:
	static void onAudio(void *param, obs_source_t *source, const struct audio_data *audio, bool muted);

	obs_source_t *parent_ = nullptr;
	obs_source_t *child_ = nullptr;
	MediaConfig cfg_{};
	bool configured_ = false;

	// Written by the audio capture callback (media decode thread).
	std::atomic<std::uint64_t> lastAudioNs_{0};
	std::atomic<float> peak_{0.0f};
	// Graphics thread.
	std::uint64_t openedAtNs_ = 0;
	std::uint64_t playingSinceNs_ = 0;
	AudioPresence presence_ = AudioPresence::Unknown;
	float gain_ = -1.0f;
	int monitoring_ = -1;
	std::uint32_t tracks_ = 0;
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
