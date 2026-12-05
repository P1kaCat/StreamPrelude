// SPDX-License-Identifier: GPL-2.0-or-later
#include "profiles/profile_store.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace sp {

using nlohmann::json;

// ---------------------------------------------------------------- enums ---

NLOHMANN_JSON_SERIALIZE_ENUM(DurationPolicy, {
						     {DurationPolicy::StopAtEnd, "stop_at_end"},
						     {DurationPolicy::LoopVideo, "loop_video"},
						     {DurationPolicy::FreezeLastFrame, "freeze_last_frame"},
						     {DurationPolicy::MatchVideoDuration, "match_video_duration"},
						     {DurationPolicy::AdaptSpeed, "adapt_speed"},
					     })

NLOHMANN_JSON_SERIALIZE_ENUM(OvertimeMode, {
						   {OvertimeMode::VideoLoop, "video_loop"},
						   {OvertimeMode::StaticImage, "static_image"},
						   {OvertimeMode::SolidColor, "solid_color"},
						   {OvertimeMode::LastIntroFrame, "last_intro_frame"},
						   {OvertimeMode::ExistingSource, "existing_source"},
					   })

NLOHMANN_JSON_SERIALIZE_ENUM(CountdownFormat, {
						      {CountdownFormat::MinutesSeconds, "mm_ss"},
						      {CountdownFormat::HoursMinutesSeconds, "hh_mm_ss"},
						      {CountdownFormat::Verbose, "verbose"},
						      {CountdownFormat::SecondsOnly, "seconds"},
					      })

NLOHMANN_JSON_SERIALIZE_ENUM(OvertimeDisplay, {
						      {OvertimeDisplay::Hide, "hide"},
						      {OvertimeDisplay::KeepZero, "keep_zero"},
						      {OvertimeDisplay::CustomText, "custom_text"},
						      {OvertimeDisplay::ElapsedOvertime, "elapsed"},
						      {OvertimeDisplay::WaitingAnimation, "waiting_animation"},
					      })

NLOHMANN_JSON_SERIALIZE_ENUM(TextAlign, {
						{TextAlign::Left, "left"},
						{TextAlign::Center, "center"},
						{TextAlign::Right, "right"},
					})

NLOHMANN_JSON_SERIALIZE_ENUM(VisualTransition, {
						       {VisualTransition::Cut, "cut"},
						       {VisualTransition::Fade, "fade"},
						       {VisualTransition::FadeToBlack, "fade_to_black"},
						       {VisualTransition::Crossfade, "crossfade"},
					       })

NLOHMANN_JSON_SERIALIZE_ENUM(LiveTransition, {
						     {LiveTransition::ObsCurrent, "obs_current"},
						     {LiveTransition::Cut, "cut"},
						     {LiveTransition::Fade, "fade"},
						     {LiveTransition::FadeToBlack, "fade_to_black"},
					     })

NLOHMANN_JSON_SERIALIZE_ENUM(AudioSourceMode, {
						      {AudioSourceMode::VideoAudio, "video_audio"},
						      {AudioSourceMode::ExternalMusic, "external_music"},
						      {AudioSourceMode::Mix, "mix"},
						      {AudioSourceMode::Silent, "silent"},
					      })

// -------------------------------------------------------------- structs ---

namespace {

template<typename T> void get(const json &j, const char *key, T &out)
{
	auto it = j.find(key);
	if (it != j.end() && !it->is_null()) {
		try {
			out = it->get<T>();
		} catch (const json::exception &) {
			// Keep the default for a malformed field rather than rejecting
			// the whole profile.
		}
	}
}

void getMs(const json &j, const char *key, Nanos &out)
{
	std::int64_t ms = nsToMs(out);
	get(j, key, ms);
	out = msToNs(std::max<std::int64_t>(ms, 0));
}

void getColor(const json &j, const char *key, Color &out)
{
	std::uint32_t v = out.argb;
	get(j, key, v);
	out.argb = v;
}

json styleToJson(const TextStyle &s)
{
	return json{{"font_family", s.fontFamily},
		    {"font_size", s.fontSize},
		    {"bold", s.bold},
		    {"italic", s.italic},
		    {"color", s.color.argb},
		    {"opacity", s.opacity},
		    {"outline", s.outline},
		    {"outline_size", s.outlineSize},
		    {"outline_color", s.outlineColor.argb},
		    {"shadow", s.shadow},
		    {"shadow_offset_x", s.shadowOffsetX},
		    {"shadow_offset_y", s.shadowOffsetY},
		    {"shadow_color", s.shadowColor.argb},
		    {"gradient", s.gradient},
		    {"gradient_color", s.gradientColor.argb},
		    {"align", s.align},
		    {"position_x", s.positionX},
		    {"position_y", s.positionY},
		    {"margin_x", s.marginX},
		    {"margin_y", s.marginY},
		    {"scale", s.scale}};
}

TextStyle styleFromJson(const json &j)
{
	TextStyle s;
	if (!j.is_object())
		return s;
	get(j, "font_family", s.fontFamily);
	get(j, "font_size", s.fontSize);
	get(j, "bold", s.bold);
	get(j, "italic", s.italic);
	getColor(j, "color", s.color);
	get(j, "opacity", s.opacity);
	get(j, "outline", s.outline);
	get(j, "outline_size", s.outlineSize);
	getColor(j, "outline_color", s.outlineColor);
	get(j, "shadow", s.shadow);
	get(j, "shadow_offset_x", s.shadowOffsetX);
	get(j, "shadow_offset_y", s.shadowOffsetY);
	getColor(j, "shadow_color", s.shadowColor);
	get(j, "gradient", s.gradient);
	getColor(j, "gradient_color", s.gradientColor);
	get(j, "align", s.align);
	get(j, "position_x", s.positionX);
	get(j, "position_y", s.positionY);
	get(j, "margin_x", s.marginX);
	get(j, "margin_y", s.marginY);
	get(j, "scale", s.scale);
	s.fontSize = std::clamp(s.fontSize, 4, 1024);
	s.opacity = std::clamp(s.opacity, 0.0, 1.0);
	s.scale = std::clamp(s.scale, 0.05, 20.0);
	return s;
}

json toJsonValue(const Profile &p)
{
	const auto &c = p.countdownSettings;
	const auto &o = p.overtime;
	const auto &a = p.audio;
	const auto &t = p.transitions;
	const auto &g = p.triggers;
	return json{
		{"name", p.name},
		{"countdown_ms", nsToMs(p.countdown)},
		{"intro_video", p.introVideoPath},
		{"duration_policy", p.durationPolicy},
		{"destination_scene", p.destinationScene},
		{"hardware_decoding", p.hardwareDecoding},
		{"countdown",
		 {{"enabled", c.enabled},
		  {"format", c.format},
		  {"style", styleToJson(c.style)},
		  {"animation",
		   {{"fade_in", c.animation.fadeIn},
		    {"pulse", c.animation.pulse},
		    {"tick_bounce", c.animation.tickBounce},
		    {"final_color_change", c.animation.finalColorChange},
		    {"final_seconds", c.animation.finalSeconds},
		    {"final_color", c.animation.finalColor.argb}}}}},
		{"overtime",
		 {{"mode", o.mode},
		  {"video", o.videoPath},
		  {"image", o.imagePath},
		  {"color", o.color.argb},
		  {"source_name", o.sourceName},
		  {"display", o.display},
		  {"custom_text", o.customText},
		  {"text_style", styleToJson(o.textStyle)}}},
		{"audio",
		 {{"mode", a.mode},
		  {"music", a.musicPath},
		  {"intro_volume", a.introVolume},
		  {"overtime_volume", a.overtimeVolume},
		  {"music_volume", a.musicVolume},
		  {"master_volume", a.masterVolume},
		  {"muted", a.muted},
		  {"fade_in_ms", nsToMs(a.fadeIn)},
		  {"fade_out_ms", nsToMs(a.fadeOut)},
		  {"crossfade_ms", nsToMs(a.crossfade)},
		  {"monitor", a.monitor},
		  {"cut_on_go_live", a.cutOnGoLive}}},
		{"transitions",
		 {{"to_overtime", t.toOvertime},
		  {"to_overtime_ms", nsToMs(t.toOvertimeDuration)},
		  {"to_live", t.toLive},
		  {"to_live_ms", nsToMs(t.toLiveDuration)}}},
		{"triggers",
		 {{"on_stream_start", g.onStreamStart},
		  {"on_intro_scene", g.onIntroSceneActivated},
		  {"intro_scene", g.introSceneName},
		  {"on_source_activated", g.onSourceActivated},
		  {"studio_mode_program_only", g.studioModeTriggerOnProgram},
		  {"auto_go_live", g.autoGoLiveAfterOvertime},
		  {"auto_go_live_delay_ms", nsToMs(g.autoGoLiveDelay)}}},
	};
}

Profile fromJsonValue(const json &j)
{
	Profile p;
	get(j, "name", p.name);
	getMs(j, "countdown_ms", p.countdown);
	get(j, "intro_video", p.introVideoPath);
	get(j, "duration_policy", p.durationPolicy);
	get(j, "destination_scene", p.destinationScene);
	get(j, "hardware_decoding", p.hardwareDecoding);

	if (auto it = j.find("countdown"); it != j.end() && it->is_object()) {
		auto &c = p.countdownSettings;
		get(*it, "enabled", c.enabled);
		get(*it, "format", c.format);
		if (auto s = it->find("style"); s != it->end())
			c.style = styleFromJson(*s);
		if (auto an = it->find("animation"); an != it->end() && an->is_object()) {
			get(*an, "fade_in", c.animation.fadeIn);
			get(*an, "pulse", c.animation.pulse);
			get(*an, "tick_bounce", c.animation.tickBounce);
			get(*an, "final_color_change", c.animation.finalColorChange);
			get(*an, "final_seconds", c.animation.finalSeconds);
			getColor(*an, "final_color", c.animation.finalColor);
			c.animation.finalSeconds = std::clamp(c.animation.finalSeconds, 0, 3600);
		}
	}
	if (auto it = j.find("overtime"); it != j.end() && it->is_object()) {
		auto &o = p.overtime;
		get(*it, "mode", o.mode);
		get(*it, "video", o.videoPath);
		get(*it, "image", o.imagePath);
		getColor(*it, "color", o.color);
		get(*it, "source_name", o.sourceName);
		get(*it, "display", o.display);
		get(*it, "custom_text", o.customText);
		if (auto s = it->find("text_style"); s != it->end())
			o.textStyle = styleFromJson(*s);
	}
	if (auto it = j.find("audio"); it != j.end() && it->is_object()) {
		auto &a = p.audio;
		get(*it, "mode", a.mode);
		get(*it, "music", a.musicPath);
		get(*it, "intro_volume", a.introVolume);
		get(*it, "overtime_volume", a.overtimeVolume);
		get(*it, "music_volume", a.musicVolume);
		get(*it, "master_volume", a.masterVolume);
		get(*it, "muted", a.muted);
		getMs(*it, "fade_in_ms", a.fadeIn);
		getMs(*it, "fade_out_ms", a.fadeOut);
		getMs(*it, "crossfade_ms", a.crossfade);
		get(*it, "monitor", a.monitor);
		get(*it, "cut_on_go_live", a.cutOnGoLive);
		for (double *v : {&a.introVolume, &a.overtimeVolume, &a.musicVolume, &a.masterVolume})
			*v = std::clamp(*v, 0.0, 1.0);
	}
	if (auto it = j.find("transitions"); it != j.end() && it->is_object()) {
		auto &t = p.transitions;
		get(*it, "to_overtime", t.toOvertime);
		getMs(*it, "to_overtime_ms", t.toOvertimeDuration);
		get(*it, "to_live", t.toLive);
		getMs(*it, "to_live_ms", t.toLiveDuration);
	}
	if (auto it = j.find("triggers"); it != j.end() && it->is_object()) {
		auto &g = p.triggers;
		get(*it, "on_stream_start", g.onStreamStart);
		get(*it, "on_intro_scene", g.onIntroSceneActivated);
		get(*it, "intro_scene", g.introSceneName);
		get(*it, "on_source_activated", g.onSourceActivated);
		get(*it, "studio_mode_program_only", g.studioModeTriggerOnProgram);
		get(*it, "auto_go_live", g.autoGoLiveAfterOvertime);
		getMs(*it, "auto_go_live_delay_ms", g.autoGoLiveDelay);
	}
	return p;
}

// --------------------------------------------------------- migrations ---
//
// Schema 0 is the minimal, unversioned format accepted for hand-written or
// third-party imports:
//   { "name": "...", "duration_seconds": 300, "intro_video": "...",
//     "overtime_video": "...", "destination_scene": "..." }
// Each step upgrades a profile object in place by exactly one version.

void migrateProfile0To1(json &p)
{
	if (p.contains("duration_seconds") && !p.contains("countdown_ms")) {
		std::int64_t secs = 300;
		get(p, "duration_seconds", secs);
		p["countdown_ms"] = std::max<std::int64_t>(secs, 0) * 1000;
		p.erase("duration_seconds");
	}
	if (p.contains("overtime_video")) {
		json &o = p["overtime"];
		if (!o.is_object())
			o = json::object();
		if (!o.contains("video"))
			o["video"] = p["overtime_video"];
		if (!o.contains("mode"))
			o["mode"] = "video_loop";
		p.erase("overtime_video");
	}
}

using ProfileMigration = void (*)(json &);
constexpr ProfileMigration kMigrations[] = {
	&migrateProfile0To1, // 0 -> 1
};
static_assert(std::size(kMigrations) == kProfileSchemaVersion, "one migration per schema version");

// Returns the version the document declares (0 when absent).
int declaredVersion(const json &doc)
{
	int v = 0;
	get(doc, "schema_version", v);
	return v;
}

ProfileError migrateProfileObject(json &p, int fromVersion)
{
	if (fromVersion > kProfileSchemaVersion)
		return ProfileError::UnsupportedVersion;
	for (int v = std::max(fromVersion, 0); v < kProfileSchemaVersion; ++v)
		kMigrations[v](p);
	return ProfileError::None;
}

std::string trimmed(const std::string &s)
{
	const auto b = s.find_first_not_of(" \t\r\n");
	if (b == std::string::npos)
		return {};
	const auto e = s.find_last_not_of(" \t\r\n");
	return s.substr(b, e - b + 1);
}

} // namespace

// ------------------------------------------------------------- errors ---

std::string_view profileErrorKey(ProfileError e) noexcept
{
	switch (e) {
	case ProfileError::None:
		return "";
	case ProfileError::NameEmpty:
		return "Profile.Error.NameEmpty";
	case ProfileError::NameExists:
		return "Profile.Error.NameExists";
	case ProfileError::NotFound:
		return "Profile.Error.NotFound";
	case ProfileError::LastProfile:
		return "Profile.Error.LastProfile";
	case ProfileError::IoError:
		return "Profile.Error.Io";
	case ProfileError::ParseError:
		return "Profile.Error.Parse";
	case ProfileError::UnsupportedVersion:
		return "Profile.Error.UnsupportedVersion";
	}
	return "";
}

// -------------------------------------------------------------- store ---

ProfileStore::ProfileStore()
{
	profiles_.push_back(Profile{});
	activeName_ = profiles_.front().name;
}

const Profile &ProfileStore::active() const
{
	if (const Profile *p = find(activeName_))
		return *p;
	return profiles_.front();
}

const Profile *ProfileStore::find(const std::string &name) const
{
	for (const auto &p : profiles_)
		if (p.name == name)
			return &p;
	return nullptr;
}

ProfileError ProfileStore::setActive(const std::string &name)
{
	if (!find(name))
		return ProfileError::NotFound;
	activeName_ = name;
	return ProfileError::None;
}

ProfileError ProfileStore::create(const std::string &rawName)
{
	const std::string name = trimmed(rawName);
	if (name.empty())
		return ProfileError::NameEmpty;
	if (find(name))
		return ProfileError::NameExists;
	Profile p;
	p.name = name;
	profiles_.push_back(std::move(p));
	return ProfileError::None;
}

ProfileError ProfileStore::rename(const std::string &from, const std::string &rawTo)
{
	const std::string to = trimmed(rawTo);
	if (to.empty())
		return ProfileError::NameEmpty;
	auto it = std::find_if(profiles_.begin(), profiles_.end(), [&](const Profile &p) { return p.name == from; });
	if (it == profiles_.end())
		return ProfileError::NotFound;
	if (from == to)
		return ProfileError::None;
	if (find(to))
		return ProfileError::NameExists;
	it->name = to;
	if (activeName_ == from)
		activeName_ = to;
	return ProfileError::None;
}

ProfileError ProfileStore::duplicate(const std::string &from, const std::string &rawTo)
{
	const std::string to = trimmed(rawTo);
	if (to.empty())
		return ProfileError::NameEmpty;
	const Profile *src = find(from);
	if (!src)
		return ProfileError::NotFound;
	if (find(to))
		return ProfileError::NameExists;
	Profile copy = *src;
	copy.name = to;
	profiles_.push_back(std::move(copy));
	return ProfileError::None;
}

ProfileError ProfileStore::remove(const std::string &name)
{
	auto it = std::find_if(profiles_.begin(), profiles_.end(), [&](const Profile &p) { return p.name == name; });
	if (it == profiles_.end())
		return ProfileError::NotFound;
	if (profiles_.size() == 1)
		return ProfileError::LastProfile;
	profiles_.erase(it);
	if (activeName_ == name)
		activeName_ = profiles_.front().name;
	return ProfileError::None;
}

ProfileError ProfileStore::update(const Profile &profile)
{
	for (auto &p : profiles_) {
		if (p.name == profile.name) {
			p = profile;
			return ProfileError::None;
		}
	}
	return ProfileError::NotFound;
}

std::string ProfileStore::uniqueName(const std::string &rawBase) const
{
	std::string base = trimmed(rawBase);
	if (base.empty())
		base = "Profile";
	if (!find(base))
		return base;
	for (int i = 2;; ++i) {
		std::string candidate = base + " (" + std::to_string(i) + ")";
		if (!find(candidate))
			return candidate;
	}
}

std::string ProfileStore::profileToJson(const Profile &p)
{
	json doc = toJsonValue(p);
	doc["schema_version"] = kProfileSchemaVersion;
	return doc.dump(2);
}

std::optional<Profile> ProfileStore::profileFromJson(const std::string &text, ProfileError *err)
{
	auto fail = [&](ProfileError e) -> std::optional<Profile> {
		if (err)
			*err = e;
		return std::nullopt;
	};
	json doc = json::parse(text, nullptr, false);
	if (doc.is_discarded() || !doc.is_object())
		return fail(ProfileError::ParseError);
	const int version = declaredVersion(doc);
	if (const ProfileError e = migrateProfileObject(doc, version); e != ProfileError::None)
		return fail(e);
	Profile p = fromJsonValue(doc);
	p.name = trimmed(p.name);
	if (p.name.empty())
		p.name = "Imported";
	if (err)
		*err = ProfileError::None;
	return p;
}

std::string ProfileStore::toJson() const
{
	json list = json::array();
	for (const auto &p : profiles_)
		list.push_back(toJsonValue(p));
	json doc{{"schema_version", kProfileSchemaVersion}, {"active", activeName_}, {"profiles", std::move(list)}};
	return doc.dump(2);
}

ProfileError ProfileStore::fromJson(const std::string &text)
{
	json doc = json::parse(text, nullptr, false);
	if (doc.is_discarded() || !doc.is_object())
		return ProfileError::ParseError;
	const int version = declaredVersion(doc);
	if (version > kProfileSchemaVersion)
		return ProfileError::UnsupportedVersion;
	auto it = doc.find("profiles");
	if (it == doc.end() || !it->is_array())
		return ProfileError::ParseError;

	std::vector<Profile> loaded;
	for (auto &item : *it) {
		if (!item.is_object())
			continue;
		migrateProfileObject(item, version);
		Profile p = fromJsonValue(item);
		p.name = trimmed(p.name);
		if (p.name.empty())
			continue;
		bool dup = std::any_of(loaded.begin(), loaded.end(), [&](const Profile &q) { return q.name == p.name; });
		if (dup)
			continue;
		loaded.push_back(std::move(p));
	}
	if (loaded.empty())
		loaded.push_back(Profile{});

	std::string active;
	get(doc, "active", active);
	profiles_ = std::move(loaded);
	activeName_ = find(active) ? active : profiles_.front().name;
	return ProfileError::None;
}

ProfileError ProfileStore::load(const std::filesystem::path &file)
{
	auto tryLoad = [&](const std::filesystem::path &f) -> ProfileError {
		auto text = readFile(f);
		if (!text)
			return ProfileError::IoError;
		return fromJson(*text);
	};
	ProfileError e = tryLoad(file);
	if (e == ProfileError::ParseError || e == ProfileError::IoError) {
		std::filesystem::path bak = file;
		bak += ".bak";
		std::error_code ec;
		if (std::filesystem::exists(bak, ec) && tryLoad(bak) == ProfileError::None)
			return ProfileError::None;
	}
	return e;
}

ProfileError ProfileStore::save(const std::filesystem::path &file) const
{
	return atomicWriteFile(file, toJson()) ? ProfileError::None : ProfileError::IoError;
}

ProfileError ProfileStore::exportProfile(const std::string &name, const std::filesystem::path &file) const
{
	const Profile *p = find(name);
	if (!p)
		return ProfileError::NotFound;
	return atomicWriteFile(file, profileToJson(*p)) ? ProfileError::None : ProfileError::IoError;
}

ProfileError ProfileStore::importProfile(const std::filesystem::path &file, std::string *importedName)
{
	auto text = readFile(file);
	if (!text)
		return ProfileError::IoError;
	ProfileError err = ProfileError::None;
	auto p = profileFromJson(*text, &err);
	if (!p)
		return err;
	p->name = uniqueName(p->name);
	if (importedName)
		*importedName = p->name;
	profiles_.push_back(std::move(*p));
	return ProfileError::None;
}

// ---------------------------------------------------------------- I/O ---

std::optional<std::string> readFile(const std::filesystem::path &file)
{
	std::ifstream in(file, std::ios::binary);
	if (!in)
		return std::nullopt;
	std::ostringstream ss;
	ss << in.rdbuf();
	if (in.bad())
		return std::nullopt;
	return ss.str();
}

bool atomicWriteFile(const std::filesystem::path &file, const std::string &data)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	if (file.has_parent_path())
		fs::create_directories(file.parent_path(), ec);

	fs::path tmp = file;
	tmp += ".tmp";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out)
			return false;
		out.write(data.data(), static_cast<std::streamsize>(data.size()));
		out.flush();
		if (!out)
			return false;
	}
	// Keep the previous good version as a backup for recovery.
	if (fs::exists(file, ec)) {
		fs::path bak = file;
		bak += ".bak";
		fs::copy_file(file, bak, fs::copy_options::overwrite_existing, ec);
	}
	// std::filesystem::rename replaces the destination atomically on POSIX and
	// uses MoveFileExW(MOVEFILE_REPLACE_EXISTING) on Windows.
	fs::rename(tmp, file, ec);
	if (ec) {
		fs::remove(tmp, ec);
		return false;
	}
	return true;
}

} // namespace sp
