// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - "Stream Introduction" and "Stream Introduction Countdown"
// OBS sources.
//
// Threading model
//  * create/destroy/update/get_properties: UI or loader thread.
//  * video_tick/video_render: graphics thread. All playback decisions are made
//    in video_tick from one controller snapshot; video_render only draws what
//    video_tick prepared (same thread, no locking).
//  * audio_render/enum_active_sources: audio thread. Child source pointers
//    never change after create(), and gains are exchanged through atomics.
#include "obs/intro_source.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>

#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>
#include <util/util_uint64.h>

#include "core/presentation.hpp"
#include "media/media_layer.hpp"
#include "obs/plugin_context.hpp"
#include "rendering/compositor.hpp"
#include "rendering/text_layer.hpp"

namespace sp::obsbridge {

namespace {

// Video drift correction. Every seek of a media source shifts its audio
// timestamps by the seek distance. libobs re-synchronises audio only on jumps
// above MAX_TS_VAR (2 s); smaller jumps leave the source's audio behind the
// mix window ("audio is lagging ... Restarting source audio"), so the stream
// receives nothing while monitoring still plays. The tolerance therefore
// stays above 2 s (only real stalls are corrected) and no check is made
// right after (re)starting, while the decoder spins up.
constexpr Nanos kSyncInterval = secToNs(2);
constexpr Nanos kSyncGrace = secToNs(5);
constexpr std::int64_t kSyncToleranceMs = 2500;
constexpr int kTrackCount = 6; // OBS audio tracks shown in the source properties

enum Slot { SlotIntro = 0, SlotOvertime = 1, SlotText = 2, SlotExternal = 3 };

UnitLabels localizedUnits()
{
	return UnitLabels{obs_module_text("Units.Hours"), obs_module_text("Units.Minutes"),
			  obs_module_text("Units.Seconds")};
}

// ------------------------------------------------------------------------
struct IntroSource {
	obs_source_t *self = nullptr;
	bool countdownOnly = false;
	bool showText = true; // per-source override ("text_mode")
	bool idlePreview = false; // countdown source: show the full duration while idle
	std::atomic<std::uint32_t> tracks{0x3F}; // OBS audio tracks 1-6 (source properties)

	std::unique_ptr<media::MediaLayer> intro;
	std::unique_ptr<media::MediaLayer> overtime;
	std::unique_ptr<media::MediaLayer> music;
	std::unique_ptr<media::ImageLayer> image;
	std::unique_ptr<render::TextLayer> text;
	std::unique_ptr<render::Compositor> comp;

	// External overtime source (weak, resolved on the graphics thread).
	obs_weak_source_t *external = nullptr;
	std::string externalName;
	Nanos externalRetryAt = 0;

	// Graphics-thread state.
	std::uint64_t seenCue = ~0ull;
	std::uint64_t seenRun = 0;
	State seenState = State::Idle;
	bool preloadReported = false;
	Nanos nextSync = 0;
	std::int64_t lastOvertimeMs = -1;
	bool introEndedPaused = false;
	std::uint32_t canvasW = 1920, canvasH = 1080;
	LayerPresentation layers{};
	TextPresentation textPres{};
	TextStyle activeStyle{};
	OvertimeMode overtimeMode = OvertimeMode::VideoLoop;
	Color overtimeColor{};

	// Audio exchange (graphics -> audio thread).
	std::atomic<float> gainIntro{0.0f}, gainOvertime{0.0f}, gainMusic{0.0f};
	float lastGain[3] = {0.0f, 0.0f, 0.0f};
	std::atomic<bool> active{false};

	// Width/height reported to OBS (independent countdown source).
	std::atomic<std::uint32_t> reportedW{0}, reportedH{0};
};

void refreshCanvas(IntroSource *s)
{
	struct obs_video_info ovi;
	if (obs_get_video_info(&ovi)) {
		s->canvasW = ovi.base_width;
		s->canvasH = ovi.base_height;
	}
}

bool treeContainsIntro(obs_source_t *root)
{
	bool found = false;
	const char *id = obs_source_get_unversioned_id(root);
	if (id && (std::string(id) == kIntroSourceId || std::string(id) == kCountdownSourceId))
		return true;
	obs_source_enum_full_tree(
		root,
		[](obs_source_t *, obs_source_t *child, void *param) {
			const char *cid = obs_source_get_unversioned_id(child);
			if (cid && std::string(cid) == kIntroSourceId)
				*static_cast<bool *>(param) = true;
		},
		&found);
	return found;
}

void releaseExternal(IntroSource *s)
{
	if (!s->external)
		return;
	if (obs_source_t *src = obs_weak_source_get_source(s->external)) {
		obs_source_dec_showing(src);
		obs_source_release(src);
	}
	obs_weak_source_release(s->external);
	s->external = nullptr;
}

void resolveExternal(IntroSource *s, const std::string &name, Nanos now)
{
	if (name != s->externalName) {
		releaseExternal(s);
		s->externalName = name;
		s->externalRetryAt = 0;
	}
	if (s->external || name.empty() || now < s->externalRetryAt)
		return;
	s->externalRetryAt = now + secToNs(2);
	obs_source_t *src = obs_get_source_by_name(name.c_str());
	if (!src)
		return;
	// Refuse sources that contain a Stream Introduction: rendering them from
	// inside the intro would recurse.
	if (treeContainsIntro(src)) {
		obs_log(LOG_WARNING, "Overtime source '%s' contains a Stream Introduction; ignored", name.c_str());
		obs_source_release(src);
		return;
	}
	obs_source_inc_showing(src);
	s->external = obs_source_get_weak_source(src);
	obs_source_release(src);
}

// Configure child layers from the profile (cheap when nothing changed).
void configureLayers(IntroSource *s, const Snapshot &snap)
{
	const Profile &p = snap.profile;
	media::MediaConfig ic;
	ic.path = p.introVideoPath;
	ic.looping = snap.playback.loopIntro;
	ic.clearOnEnd = snap.playback.clearOnEnd && p.overtime.mode != OvertimeMode::LastIntroFrame;
	ic.speedPercent = snap.playback.speedPercent;
	ic.hardwareDecoding = p.hardwareDecoding;
	s->intro->configure(ic);

	media::MediaConfig oc;
	oc.path = p.overtime.mode == OvertimeMode::VideoLoop ? p.overtime.videoPath : std::string();
	oc.looping = true;
	oc.clearOnEnd = false;
	oc.hardwareDecoding = p.hardwareDecoding;
	s->overtime->configure(oc);

	media::MediaConfig mc;
	const bool useMusic = p.audio.mode == AudioSourceMode::ExternalMusic || p.audio.mode == AudioSourceMode::Mix;
	mc.path = useMusic ? p.audio.musicPath : std::string();
	mc.looping = true;
	mc.hardwareDecoding = false; // audio only
	s->music->configure(mc);

	s->image->configure(p.overtime.mode == OvertimeMode::StaticImage ? p.overtime.imagePath : std::string());
	s->overtimeMode = p.overtime.mode;
	s->overtimeColor = p.overtime.color;
}

// Readiness check while PRELOADING. Returns true once a result was reported.
bool checkPreload(IntroSource *s, const Snapshot &snap, IntroController &ctl)
{
	using media::Readiness;
	struct Req {
		Readiness r;
		const char *missingKey;
		const char *failKey;
		std::string path;
	};
	const Profile &p = snap.profile;
	Req reqs[] = {
		{s->intro->readiness(), "Error.IntroFileMissing", "Error.IntroDecode", p.introVideoPath},
		{s->overtime->readiness(), "Error.OvertimeFileMissing", "Error.OvertimeDecode", p.overtime.videoPath},
		{s->image->readiness(), "Error.OvertimeImageMissing", "Error.OvertimeImageDecode", p.overtime.imagePath},
		{s->music->readiness(), "Error.MusicFileMissing", "Error.MusicDecode", p.audio.musicPath},
	};
	bool loading = false;
	for (const auto &r : reqs) {
		if (r.r == Readiness::Missing) {
			ctl.reportPreloadResult(snap.cueId, false, r.missingKey, r.path);
			return true;
		}
		if (r.r == Readiness::Failed) {
			ctl.reportPreloadResult(snap.cueId, false, r.failKey, r.path);
			return true;
		}
		if (r.r == Readiness::Loading)
			loading = true;
	}
	if (p.overtime.mode == OvertimeMode::VideoLoop && p.overtime.videoPath.empty()) {
		ctl.reportPreloadResult(snap.cueId, false, "Error.OvertimeNotConfigured");
		return true;
	}
	if (loading)
		return false;
	ctl.reportPreloadResult(snap.cueId, true);
	return true;
}

void cueMedia(IntroSource *s)
{
	// Back to the first frame, paused. Never play here: audio decoded while
	// cueing would sit in libobs's buffer with stale timestamps and make OBS
	// add global audio buffering. A seek on a paused media source still
	// decodes the target frame.
	for (auto *layer : {s->intro.get(), s->overtime.get(), s->music.get()}) {
		if (!layer->hasFile())
			continue;
		layer->pause();
		layer->seekMs(0);
	}
	s->introEndedPaused = false;
	s->lastOvertimeMs = -1;
}

void driveMedia(IntroSource *s, const Snapshot &snap, PluginContext &ctx)
{
	const bool stateChanged = snap.state != s->seenState;
	const bool newRun = snap.runId != s->seenRun;
	const State st = snap.state;

	if (newRun && (st == State::IntroRunning || st == State::TransitionToOvertime)) {
		if (st == State::IntroRunning)
			s->intro->restart();
		s->music->restart();
		s->nextSync = snap.now + kSyncGrace;
		s->introEndedPaused = false;
	}

	switch (st) {
	case State::IntroRunning:
		if (stateChanged && s->seenState == State::IntroPaused) {
			s->intro->play();
			s->music->play();
			s->nextSync = snap.now + kSyncGrace;
		}
		s->overtime->pause(); // hidden until the countdown ends
		// Drift correction: the countdown is the reference clock. If the
		// decoder lags (stalls, dropped frames) beyond tolerance, seek.
		if (snap.now >= s->nextSync && s->intro->hasFile()) {
			s->nextSync = snap.now + kSyncInterval;
			const Nanos videoDur = msToNs(s->intro->durationMs());
			const auto expected = expectedMediaTime(snap.elapsed, videoDur, snap.playback);
			if (expected && s->intro->state() == OBS_MEDIA_STATE_PLAYING) {
				const std::int64_t drift = s->intro->timeMs() - nsToMs(*expected);
				ctx.updateStats([&](RuntimeStats &r) { r.lastIntroDriftMs = drift; });
				if (std::llabs(drift) > kSyncToleranceMs) {
					s->intro->seekMs(nsToMs(*expected));
					ctx.updateStats([](RuntimeStats &r) { ++r.introResyncs; });
				}
			}
		}
		break;
	case State::IntroPaused:
		if (stateChanged) {
			s->intro->pause();
			s->music->pause();
		}
		break;
	case State::TransitionToOvertime:
		if (stateChanged || newRun) {
			if (s->overtimeMode == OvertimeMode::VideoLoop)
				s->overtime->restart();
			if (s->overtimeMode == OvertimeMode::LastIntroFrame)
				s->intro->pause();
			if (s->seenState == State::IntroPaused || newRun)
				s->music->play();
			s->lastOvertimeMs = -1;
		}
		break;
	case State::OvertimeRunning:
		if (stateChanged && !s->introEndedPaused) {
			s->intro->pause(); // hidden now: stop decoding it
			s->introEndedPaused = true;
		}
		break;
	case State::Completed:
	case State::Idle:
	case State::Error:
	case State::Ready:
		// Enforced every tick (pause() is a no-op unless playing): a media
		// source starts playing by itself when its file is (re)opened, and
		// an unheard player still feeds libobs's audio pipeline.
		s->intro->pause();
		s->overtime->pause();
		s->music->pause();
		break;
	default:
		break;
	}

	// Overtime loop instrumentation: count loops and ticks where the loop
	// was not actually playing (a real measure of interruptions).
	if ((st == State::OvertimeRunning || st == State::TransitionToOvertime) &&
	    s->overtimeMode == OvertimeMode::VideoLoop && s->overtime->hasFile()) {
		const std::int64_t t = s->overtime->timeMs();
		const bool playing = s->overtime->state() == OBS_MEDIA_STATE_PLAYING;
		if (s->lastOvertimeMs >= 0 && t + 500 < s->lastOvertimeMs)
			ctx.updateStats([](RuntimeStats &r) { ++r.overtimeLoops; });
		if (!playing && s->lastOvertimeMs >= 0)
			ctx.updateStats([](RuntimeStats &r) { ++r.overtimeStallTicks; });
		s->lastOvertimeMs = t;
	}

	if (s->intro->hasFile() && s->intro->durationMs() > 0)
		ctx.reportVideoDuration(s->intro->config().path, msToNs(s->intro->durationMs()));
}

void updateText(IntroSource *s, const Snapshot &snap)
{
	if (s->countdownOnly && s->idlePreview && snap.state == State::Idle && s->showText) {
		// Placement preview: the full countdown as it will appear at start.
		Snapshot preview = snap;
		preview.state = State::Ready;
		preview.elapsed = 0;
		preview.remaining = snap.countdownTotal > 0 ? snap.countdownTotal
							     : snap.profile.countdown;
		preview.inOvertimePhase = false;
		s->textPres = presentText(preview, localizedUnits());
	} else {
		s->textPres = s->showText ? presentText(snap, localizedUnits()) : TextPresentation{};
	}
	if (!s->textPres.visible)
		return;
	s->activeStyle = s->textPres.overtimeStyle ? snap.profile.overtime.textStyle
						   : snap.profile.countdownSettings.style;
	s->text->set(s->textPres.text, s->activeStyle, s->textPres.color);
}

// Audio routing for the three media layers. Gains are applied as the child
// sources' libobs volume, so the mix sent to the scene and the monitoring
// device (if enabled) both follow fades and volumes; introAudioRender only
// sums the children.
void applyAudio(IntroSource *s, const Snapshot &snap, PluginContext &ctx, const LayerGains &g)
{
	const std::uint64_t now = os_gettime_ns();
	const std::uint32_t tracks = s->tracks.load();
	const bool monitor = snap.profile.audio.monitor;
	media::MediaLayer *layers[3] = {s->intro.get(), s->overtime.get(), s->music.get()};
	const double gains[3] = {g.intro, g.overtime, g.music};
	int presence[3];
	float peaks[3];
	for (int i = 0; i < 3; ++i) {
		layers[i]->setGain(static_cast<float>(gains[i]));
		layers[i]->setTracks(tracks);
		layers[i]->setMonitoring(monitor);
		layers[i]->updateAudioPresence(now);
		presence[i] = static_cast<int>(layers[i]->audioPresence());
		peaks[i] = layers[i]->takePeak();
	}
	if (!ctx.ownsAudio(s))
		return;
	ctx.updateStats([&](RuntimeStats &r) {
		r.introAudio = presence[0];
		r.overtimeAudio = presence[1];
		r.musicAudio = presence[2];
		// Decay so the dock meter stays readable at 10 Hz.
		r.introPeak = std::max(peaks[0], r.introPeak * 0.85f);
		r.overtimePeak = std::max(peaks[1], r.overtimePeak * 0.85f);
		r.musicPeak = std::max(peaks[2], r.musicPeak * 0.85f);
		r.outputGainIntro = static_cast<float>(gains[0]);
		r.outputGainOvertime = static_cast<float>(gains[1]);
		r.outputGainMusic = static_cast<float>(gains[2]);
	});
}

// ----------------------------------------------------------- callbacks ---

const char *introGetName(void *)
{
	return obs_module_text("StreamIntroduction");
}

const char *countdownGetName(void *)
{
	return obs_module_text("StreamIntroductionCountdown");
}

void sourceUpdate(void *data, obs_data_t *settings)
{
	auto *s = static_cast<IntroSource *>(data);
	s->showText = std::string(obs_data_get_string(settings, "text_mode")) != "hidden";
	s->idlePreview = obs_data_get_bool(settings, "idle_preview");
	std::uint32_t mask = 0;
	for (int i = 0; i < kTrackCount; ++i) {
		const std::string key = "track_" + std::to_string(i + 1);
		if (obs_data_get_bool(settings, key.c_str()))
			mask |= 1u << i;
	}
	s->tracks = mask;
}

void *createCommon(obs_data_t *settings, obs_source_t *source, bool countdownOnly)
{
	auto *s = new IntroSource();
	s->self = source;
	s->countdownOnly = countdownOnly;
	s->comp = std::make_unique<render::Compositor>();
	s->text = std::make_unique<render::TextLayer>(source, "text");
	if (!countdownOnly) {
		s->intro = std::make_unique<media::MediaLayer>(source, "intro");
		s->overtime = std::make_unique<media::MediaLayer>(source, "overtime");
		s->music = std::make_unique<media::MediaLayer>(source, "music");
		s->image = std::make_unique<media::ImageLayer>(source, "image");
		if (auto *ctx = PluginContext::instance())
			ctx->registerRenderer(s);
	}
	refreshCanvas(s);
	sourceUpdate(s, settings);
	return s;
}

void *introCreate(obs_data_t *settings, obs_source_t *source)
{
	return createCommon(settings, source, false);
}

void *countdownCreate(obs_data_t *settings, obs_source_t *source)
{
	return createCommon(settings, source, true);
}

void sourceDestroy(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	if (auto *ctx = PluginContext::instance())
		ctx->unregisterRenderer(s);
	releaseExternal(s);
	// Children are released by their owners; the compositor frees GPU objects.
	delete s;
}

void sourceDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "text_mode", "profile");
	obs_data_set_default_bool(settings, "idle_preview", false);
	for (int i = 0; i < kTrackCount; ++i)
		obs_data_set_default_bool(settings, ("track_" + std::to_string(i + 1)).c_str(), true);
}

obs_properties_t *sourceProperties(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	obs_properties_t *props = obs_properties_create();
	if (!s || !s->countdownOnly) {
		obs_property_t *mode = obs_properties_add_list(props, "text_mode", obs_module_text("Source.TextMode"),
							       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
		obs_property_list_add_string(mode, obs_module_text("Source.TextMode.Profile"), "profile");
		obs_property_list_add_string(mode, obs_module_text("Source.TextMode.Hidden"), "hidden");
	}
	if (s && s->countdownOnly) {
		obs_properties_add_bool(props, "idle_preview", obs_module_text("Source.IdlePreview"));
		obs_properties_add_text(props, "help", obs_module_text("Source.CountdownHelp"), OBS_TEXT_INFO);
		return props;
	}
	for (int i = 0; i < kTrackCount; ++i) {
		const std::string key = "track_" + std::to_string(i + 1);
		const std::string label = std::string(obs_module_text("Source.Track")) + " " + std::to_string(i + 1);
		obs_properties_add_bool(props, key.c_str(), label.c_str());
	}
	obs_properties_add_text(props, "help", obs_module_text("Source.Help"), OBS_TEXT_INFO);
	return props;
}

void sourceActivate(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	s->active = true;
	auto *ctx = PluginContext::instance();
	if (!ctx || s->countdownOnly)
		return;
	// activate == shown in Program (never for Studio Mode preview only).
	const bool trigger = ctx->withProfiles([](ProfileStore &p) { return p.active().triggers.onSourceActivated; });
	if (trigger)
		ctx->startFromTrigger("source-activated");
}

void sourceDeactivate(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	s->active = false;
	// audio_render is no longer called for an inactive source: hand the
	// audio over explicitly so another active instance can take it.
	if (auto *ctx = PluginContext::instance())
		ctx->claimAudio(s, false);
}

std::uint32_t sourceWidth(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	return s->countdownOnly ? s->reportedW.load() : s->canvasW;
}

std::uint32_t sourceHeight(void *data)
{
	auto *s = static_cast<IntroSource *>(data);
	return s->countdownOnly ? s->reportedH.load() : s->canvasH;
}

void sourceTick(void *data, float)
{
	auto *s = static_cast<IntroSource *>(data);
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	refreshCanvas(s);
	IntroController &ctl = ctx->controller();
	const Snapshot snap = ctl.snapshot();

	if (!s->countdownOnly) {
		configureLayers(s, snap);
		if (s->overtimeMode == OvertimeMode::ExistingSource)
			resolveExternal(s, snap.profile.overtime.sourceName, snap.now);
		else
			resolveExternal(s, std::string(), snap.now);

		if (snap.cueId != s->seenCue) {
			s->seenCue = snap.cueId;
			cueMedia(s);
			s->preloadReported = false;
		}
		if (snap.state == State::Preloading && !s->preloadReported)
			s->preloadReported = checkPreload(s, snap, ctl);

		driveMedia(s, snap, *ctx);
		s->layers = presentLayers(snap);

		const LayerGains g = computeLayerGains(snap.profile.audio, snap.profile.transitions.toOvertime,
						       presentAudio(snap));
		s->gainIntro = static_cast<float>(g.intro);
		s->gainOvertime = static_cast<float>(g.overtime);
		s->gainMusic = static_cast<float>(g.music);
		applyAudio(s, snap, *ctx, g);
	}

	updateText(s, snap);
	if (s->countdownOnly) {
		s->reportedW = s->textPres.visible ? s->text->boundsWidth(s->activeStyle) : 0;
		s->reportedH = s->textPres.visible ? s->text->boundsHeight(s->activeStyle) : 0;
	}

	s->seenState = snap.state;
	s->seenRun = snap.runId;
}

void sourceRender(void *data, gs_effect_t *)
{
	auto *s = static_cast<IntroSource *>(data);
	render::Compositor &comp = *s->comp;
	const render::Rect canvas{0, 0, static_cast<float>(s->canvasW), static_cast<float>(s->canvasH)};

	if (!s->countdownOnly) {
		if (s->layers.intro > 0.0f && s->intro->hasFile())
			comp.drawSourceFitted(SlotIntro, s->intro->source(), s->canvasW, s->canvasH, s->layers.intro);
		if (s->layers.black > 0.0f)
			comp.drawColor(canvas, Color{0xFF000000u}, s->layers.black);
		if (s->layers.overtime > 0.0f) {
			switch (s->overtimeMode) {
			case OvertimeMode::VideoLoop:
				comp.drawSourceFitted(SlotOvertime, s->overtime->source(), s->canvasW, s->canvasH,
						      s->layers.overtime);
				break;
			case OvertimeMode::StaticImage:
				comp.drawSourceFitted(SlotOvertime, s->image->source(), s->canvasW, s->canvasH,
						      s->layers.overtime);
				break;
			case OvertimeMode::SolidColor:
				comp.drawColor(canvas, s->overtimeColor, s->layers.overtime);
				break;
			case OvertimeMode::ExistingSource:
				if (s->external) {
					if (obs_source_t *ext = obs_weak_source_get_source(s->external)) {
						comp.drawSourceFitted(SlotExternal, ext, s->canvasW, s->canvasH,
								      s->layers.overtime);
						obs_source_release(ext);
					}
				}
				break;
			case OvertimeMode::LastIntroFrame:
				break; // handled by the intro layer
			}
		}
	}

	if (s->textPres.visible) {
		if (s->countdownOnly)
			s->text->drawAtOrigin(comp, SlotText, s->activeStyle, s->textPres.opacity, s->textPres.scale);
		else
			s->text->drawAnchored(comp, SlotText, s->activeStyle, s->canvasW, s->canvasH,
					      s->textPres.opacity, s->textPres.scale);
	}
}

// Sums the audible children's audio (gains are already applied as each
// child's libobs volume, see applyAudio). Only children that are audible now
// or were audible in the previous buffer take part: a silent child can hold
// stale audio with an old timestamp, and using it as the reference time would
// push the audible children out of the buffer (silence).
bool introAudioRender(void *data, uint64_t *ts_out, struct obs_source_audio_mix *out, uint32_t mixers,
		      size_t channels, size_t sample_rate)
{
	auto *s = static_cast<IntroSource *>(data);
	auto *ctx = PluginContext::instance();
	if (!ctx || !ctx->claimAudio(s, s->active.load()))
		return false;

	obs_source_t *children[3] = {s->intro->source(), s->overtime->source(), s->music->source()};
	const float target[3] = {s->gainIntro.load(), s->gainOvertime.load(), s->gainMusic.load()};
	bool audible[3];
	for (int i = 0; i < 3; ++i) {
		audible[i] = children[i] && (target[i] > 0.0f || s->lastGain[i] > 0.0f);
		s->lastGain[i] = target[i];
	}

	uint64_t minTs = 0;
	for (int i = 0; i < 3; ++i) {
		if (!audible[i] || obs_source_audio_pending(children[i]))
			continue;
		const uint64_t ts = obs_source_get_audio_timestamp(children[i]);
		if (ts && (!minTs || ts < minTs))
			minTs = ts;
	}
	if (!minTs)
		return false;

	for (int i = 0; i < 3; ++i) {
		obs_source_t *c = children[i];
		if (!audible[i] || obs_source_audio_pending(c))
			continue;
		const uint64_t ts = obs_source_get_audio_timestamp(c);
		if (!ts)
			continue;
		const size_t offset = static_cast<size_t>(util_mul_div64(ts - minTs, sample_rate, 1000000000ULL));
		if (offset >= AUDIO_OUTPUT_FRAMES)
			continue;

		struct obs_source_audio_mix childMix;
		obs_source_get_audio_mix(c, &childMix);
		const size_t frames = AUDIO_OUTPUT_FRAMES - offset;
		for (size_t mix = 0; mix < MAX_AUDIO_MIXES; ++mix) {
			if ((mixers & (1u << mix)) == 0)
				continue;
			for (size_t ch = 0; ch < channels; ++ch) {
				float *dst = out->output[mix].data[ch];
				const float *src = childMix.output[mix].data[ch];
				if (!dst || !src)
					continue;
				for (size_t f = 0; f < frames; ++f)
					dst[offset + f] += src[f];
			}
		}
	}
	*ts_out = minTs;
	return true;
}

void introEnumActive(void *data, obs_source_enum_proc_t cb, void *param)
{
	auto *s = static_cast<IntroSource *>(data);
	if (!s->countdownOnly) {
		for (obs_source_t *c : {s->intro->source(), s->overtime->source(), s->music->source(),
					s->image->source()})
			if (c)
				cb(s->self, c, param);
	}
	if (obs_source_t *t = s->text->source())
		cb(s->self, t, param);
}

} // namespace

void registerSources()
{
	struct obs_source_info intro = {};
	intro.id = kIntroSourceId;
	intro.type = OBS_SOURCE_TYPE_INPUT;
	// Composite, not OBS_SOURCE_AUDIO: libobs refuses to register a source
	// that is both (obs_register_source_s, "Composite sources cannot be audio
	// sources"). Audio still reaches the output: libobs calls audio_render for
	// composite sources in the scene tree (like scenes and transitions), and
	// introAudioRender mixes the private intro/overtime/music children.
	intro.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_COMPOSITE;
	intro.get_name = introGetName;
	intro.create = introCreate;
	intro.destroy = sourceDestroy;
	intro.update = sourceUpdate;
	intro.get_defaults = sourceDefaults;
	intro.get_properties = sourceProperties;
	intro.activate = sourceActivate;
	intro.deactivate = sourceDeactivate;
	intro.get_width = sourceWidth;
	intro.get_height = sourceHeight;
	intro.video_tick = sourceTick;
	intro.video_render = sourceRender;
	intro.audio_render = introAudioRender;
	intro.enum_active_sources = introEnumActive;
	intro.enum_all_sources = introEnumActive;
	intro.icon_type = OBS_ICON_TYPE_MEDIA;
	obs_register_source(&intro);

	struct obs_source_info cd = {};
	cd.id = kCountdownSourceId;
	cd.type = OBS_SOURCE_TYPE_INPUT;
	cd.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	cd.get_name = countdownGetName;
	cd.create = countdownCreate;
	cd.destroy = sourceDestroy;
	cd.update = sourceUpdate;
	cd.get_defaults = sourceDefaults;
	cd.get_properties = sourceProperties;
	cd.get_width = sourceWidth;
	cd.get_height = sourceHeight;
	cd.video_tick = sourceTick;
	cd.video_render = sourceRender;
	cd.enum_active_sources = introEnumActive;
	cd.enum_all_sources = introEnumActive;
	cd.icon_type = OBS_ICON_TYPE_TEXT;
	obs_register_source(&cd);
}

} // namespace sp::obsbridge
