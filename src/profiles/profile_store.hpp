// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - profile collection, versioned serialization and atomic I/O.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/settings.hpp"

namespace sp {

// Current on-disk schema. Bump together with a migration step in
// profile_store.cpp (see migrate()).
inline constexpr int kProfileSchemaVersion = 1;

enum class ProfileError {
	None,
	NameEmpty,
	NameExists,
	NotFound,
	LastProfile,
	IoError,
	ParseError,
	UnsupportedVersion,
};

std::string_view profileErrorKey(ProfileError e) noexcept; // locale key

class ProfileStore {
public:
	ProfileStore();

	const std::vector<Profile> &profiles() const { return profiles_; }
	const Profile &active() const;
	const std::string &activeName() const { return activeName_; }
	const Profile *find(const std::string &name) const;

	ProfileError setActive(const std::string &name);
	ProfileError create(const std::string &name);
	ProfileError rename(const std::string &from, const std::string &to);
	ProfileError duplicate(const std::string &from, const std::string &to);
	ProfileError remove(const std::string &name);
	ProfileError update(const Profile &profile); // replaces by name

	// Returns a free name derived from `base` ("Gaming", "Gaming (2)", ...).
	std::string uniqueName(const std::string &base) const;

	// Whole-store persistence (atomic: temp file + rename, with .bak copy).
	ProfileError load(const std::filesystem::path &file);
	ProfileError save(const std::filesystem::path &file) const;

	// Single-profile import/export. Import renames on collision and returns
	// the final name through `importedName`.
	ProfileError exportProfile(const std::string &name, const std::filesystem::path &file) const;
	ProfileError importProfile(const std::filesystem::path &file, std::string *importedName = nullptr);

	// Serialization helpers (exposed for tests and obs-websocket).
	std::string toJson() const;
	ProfileError fromJson(const std::string &json);
	static std::string profileToJson(const Profile &p);
	static std::optional<Profile> profileFromJson(const std::string &json, ProfileError *err = nullptr);

private:
	std::vector<Profile> profiles_;
	std::string activeName_;
};

// Writes `data` to `file` atomically: a crash or power loss leaves either the
// old or the new content, never a truncated file.
bool atomicWriteFile(const std::filesystem::path &file, const std::string &data);
std::optional<std::string> readFile(const std::filesystem::path &file);

} // namespace sp
