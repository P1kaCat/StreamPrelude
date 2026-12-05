// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include <filesystem>
#include <fstream>

#include "profiles/profile_store.hpp"

using namespace sp;
namespace fs = std::filesystem;

namespace {
fs::path tempDir(const char *name)
{
	fs::path d = fs::temp_directory_path() / "streamprelude-tests" / name;
	std::error_code ec;
	fs::remove_all(d, ec);
	fs::create_directories(d);
	return d;
}
} // namespace

TEST_CASE("profiles: create, rename, duplicate, delete")
{
	ProfileStore s;
	CHECK_EQ(s.profiles().size(), 1u);
	CHECK(s.create("Gaming") == ProfileError::None);
	CHECK(s.create("  Gaming ") == ProfileError::NameExists);
	CHECK(s.create("   ") == ProfileError::NameEmpty);
	CHECK(s.setActive("Gaming") == ProfileError::None);
	CHECK(s.rename("Gaming", "Minecraft") == ProfileError::None);
	CHECK_EQ(s.activeName(), std::string("Minecraft"));
	CHECK(s.duplicate("Minecraft", "Minecraft Night") == ProfileError::None);
	CHECK(s.duplicate("Nope", "X") == ProfileError::NotFound);
	CHECK(s.remove("Minecraft") == ProfileError::None);
	CHECK(s.find("Minecraft") == nullptr);
	CHECK(s.find(s.activeName()) != nullptr);
	CHECK(s.remove("Default") == ProfileError::None);
	CHECK(s.remove("Minecraft Night") == ProfileError::LastProfile);
	CHECK_EQ(s.uniqueName("Minecraft Night"), std::string("Minecraft Night (2)"));
}

TEST_CASE("profiles: serialization round trip preserves every field")
{
	ProfileStore s;
	Profile p;
	p.name = "Événement spécial";
	p.countdown = secToNs(1234);
	p.introVideoPath = "C:/Vidéos/intro.mp4";
	p.durationPolicy = DurationPolicy::AdaptSpeed;
	p.destinationScene = "Gameplay";
	p.hardwareDecoding = false;
	p.countdownSettings.format = CountdownFormat::HoursMinutesSeconds;
	p.countdownSettings.style.fontFamily = "Segoe UI";
	p.countdownSettings.style.color = Color{0xFF00FF00u};
	p.countdownSettings.style.align = TextAlign::Right;
	p.countdownSettings.animation.pulse = true;
	p.overtime.mode = OvertimeMode::ExistingSource;
	p.overtime.sourceName = "Webcam";
	p.overtime.display = OvertimeDisplay::ElapsedOvertime;
	p.overtime.customText = "Le live commence bientôt...";
	p.audio.mode = AudioSourceMode::Mix;
	p.audio.musicVolume = 0.25;
	p.audio.fadeOut = msToNs(2500);
	p.audio.crossfade = msToNs(700);
	p.audio.monitor = true;
	p.audio.cutOnGoLive = true;
	p.transitions.toOvertime = VisualTransition::FadeToBlack;
	p.transitions.toLive = LiveTransition::Fade;
	p.triggers.onStreamStart = true;
	p.triggers.autoGoLiveDelay = secToNs(30);

	auto back = ProfileStore::profileFromJson(ProfileStore::profileToJson(p));
	CHECK(back.has_value());
	if (!back)
		return;
	CHECK_EQ(back->name, p.name);
	CHECK_EQ(back->countdown, p.countdown);
	CHECK_EQ(back->introVideoPath, p.introVideoPath);
	CHECK(back->durationPolicy == p.durationPolicy);
	CHECK_EQ(back->destinationScene, p.destinationScene);
	CHECK_EQ(back->hardwareDecoding, false);
	CHECK(back->countdownSettings.format == CountdownFormat::HoursMinutesSeconds);
	CHECK_EQ(back->countdownSettings.style.fontFamily, std::string("Segoe UI"));
	CHECK(back->countdownSettings.style.color == Color{0xFF00FF00u});
	CHECK(back->countdownSettings.style.align == TextAlign::Right);
	CHECK(back->countdownSettings.animation.pulse);
	CHECK(back->overtime.mode == OvertimeMode::ExistingSource);
	CHECK_EQ(back->overtime.sourceName, std::string("Webcam"));
	CHECK(back->overtime.display == OvertimeDisplay::ElapsedOvertime);
	CHECK_EQ(back->overtime.customText, p.overtime.customText);
	CHECK(back->audio.mode == AudioSourceMode::Mix);
	CHECK_NEAR(back->audio.musicVolume, 0.25, 1e-9);
	CHECK_EQ(back->audio.fadeOut, msToNs(2500));
	CHECK_EQ(back->audio.crossfade, msToNs(700));
	CHECK(back->audio.monitor);
	CHECK(back->audio.cutOnGoLive);
	CHECK(back->transitions.toOvertime == VisualTransition::FadeToBlack);
	CHECK(back->transitions.toLive == LiveTransition::Fade);
	CHECK(back->triggers.onStreamStart);
	CHECK_EQ(back->triggers.autoGoLiveDelay, secToNs(30));
}

TEST_CASE("profiles: migration from unversioned schema 0")
{
	const std::string v0 = R"({
		"name": "Legacy",
		"duration_seconds": 240,
		"intro_video": "intro.mp4",
		"overtime_video": "loop.webm",
		"destination_scene": "Gameplay"
	})";
	ProfileError err = ProfileError::IoError;
	auto p = ProfileStore::profileFromJson(v0, &err);
	CHECK(err == ProfileError::None);
	CHECK(p.has_value());
	if (!p)
		return;
	CHECK_EQ(p->countdown, secToNs(240));
	CHECK_EQ(p->overtime.videoPath, std::string("loop.webm"));
	CHECK(p->overtime.mode == OvertimeMode::VideoLoop);
	CHECK_EQ(p->destinationScene, std::string("Gameplay"));
}

TEST_CASE("profiles: newer schema and garbage are rejected")
{
	ProfileError err = ProfileError::None;
	CHECK(!ProfileStore::profileFromJson(R"({"schema_version": 999, "name": "Future"})", &err));
	CHECK(err == ProfileError::UnsupportedVersion);
	CHECK(!ProfileStore::profileFromJson("{not json", &err));
	CHECK(err == ProfileError::ParseError);
	ProfileStore s;
	CHECK(s.fromJson(R"({"schema_version": 999, "profiles": []})") == ProfileError::UnsupportedVersion);
	CHECK_EQ(s.profiles().size(), 1u); // untouched
}

TEST_CASE("profiles: malformed fields fall back to defaults and are clamped")
{
	auto p = ProfileStore::profileFromJson(
		R"({"schema_version":1,"name":"X","countdown_ms":"oops","audio":{"music_volume":7.5}})");
	CHECK(p.has_value());
	if (!p)
		return;
	CHECK_EQ(p->countdown, secToNs(300));
	CHECK_NEAR(p->audio.musicVolume, 1.0, 1e-9);
}

TEST_CASE("profiles: atomic save, load and backup recovery")
{
	const fs::path dir = tempDir("atomic");
	const fs::path file = dir / "profiles.json";
	ProfileStore s;
	s.create("Gaming");
	s.setActive("Gaming");
	CHECK(s.save(file) == ProfileError::None);
	CHECK(!fs::exists(dir / "profiles.json.tmp"));
	s.create("Just Chatting");
	CHECK(s.save(file) == ProfileError::None); // creates .bak of previous
	CHECK(fs::exists(dir / "profiles.json.bak"));

	ProfileStore loaded;
	CHECK(loaded.load(file) == ProfileError::None);
	CHECK_EQ(loaded.profiles().size(), 3u);
	CHECK_EQ(loaded.activeName(), std::string("Gaming"));

	// Simulate corruption of the main file: the backup is used.
	{
		std::ofstream out(file, std::ios::trunc);
		out << "{ truncated";
	}
	ProfileStore recovered;
	CHECK(recovered.load(file) == ProfileError::None);
	CHECK(recovered.find("Gaming") != nullptr);

	ProfileStore missing;
	CHECK(missing.load(dir / "does-not-exist.json") == ProfileError::IoError);
}

TEST_CASE("profiles: export and import with name collision")
{
	const fs::path dir = tempDir("export");
	ProfileStore s;
	s.create("Minecraft");
	Profile p = *s.find("Minecraft");
	p.countdown = secToNs(90);
	s.update(p);
	CHECK(s.exportProfile("Minecraft", dir / "mc.json") == ProfileError::None);
	std::string name;
	CHECK(s.importProfile(dir / "mc.json", &name) == ProfileError::None);
	CHECK_EQ(name, std::string("Minecraft (2)"));
	CHECK_EQ(s.find(name)->countdown, secToNs(90));
	CHECK(s.importProfile(dir / "nope.json") == ProfileError::IoError);
}
