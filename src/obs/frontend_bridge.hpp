// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - integration with the OBS frontend: going live (scene switch),
// automation triggers, Studio Mode and lifecycle events.
#pragma once

#include <string>
#include <vector>

namespace sp::obsbridge {

void frontendInit();
void frontendShutdown();

// UI thread only.
std::vector<std::string> sceneNames();
std::vector<std::string> sourceNamesForOvertime(); // excludes Stream Introduction sources
void openPreviewProjector();                        // windowed projector of the first intro source

} // namespace sp::obsbridge
