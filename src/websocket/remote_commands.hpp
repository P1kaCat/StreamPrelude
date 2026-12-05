// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - transport-independent remote command handling (JSON in/out).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/intro_controller.hpp"

namespace sp::remote {

inline constexpr const char *kVendorName = "StreamPrelude";
inline constexpr const char *kStateChangedEvent = "IntroStateChanged";

struct RemoteHost {
	IntroController *controller = nullptr;
	// Starts the intro honoring duplicate-trigger protection.
	std::function<void()> start;
	std::function<std::vector<std::string>()> profileNames;
	std::function<std::string()> activeProfile;
	// Returns an empty string on success, otherwise an error key.
	std::function<std::string(const std::string &)> setActiveProfile;
	std::function<std::string()> statsJson; // optional, JSON object
};

std::vector<std::string> requestTypes();

// Returns the response as a JSON object string. Never throws.
std::string handleRequest(RemoteHost &host, const std::string &type, const std::string &requestJson);

// Payload of the IntroStateChanged event / GetStatus response.
std::string statusJson(const Snapshot &s, State previous, const std::string &statsJson = {});

} // namespace sp::remote
