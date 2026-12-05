// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - maps a controller snapshot to what renderers must show/play.
// Pure functions: unit-tested without OBS.
#pragma once

#include <string>

#include "core/countdown_format.hpp"
#include "core/intro_controller.hpp"
#include "transitions/curves.hpp"

namespace sp {

struct TextPresentation {
	bool visible = false;
	std::string text;
	bool overtimeStyle = false; // use profile.overtime.textStyle
	Color color{};
	float opacity = 1.0f;
	float scale = 1.0f;
};

struct LayerPresentation {
	float intro = 0.0f;
	float overtime = 0.0f;
	float black = 0.0f;
};

TextPresentation presentText(const Snapshot &s, const UnitLabels &units = {});
LayerPresentation presentLayers(const Snapshot &s);
AudioPhase presentAudio(const Snapshot &s);

} // namespace sp
