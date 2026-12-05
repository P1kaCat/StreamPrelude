// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - GPU compositing helpers (graphics thread only).
#pragma once

#include <cstdint>

#include <obs.h>

#include "core/settings.hpp"

namespace sp::render {

struct Rect {
	float x = 0, y = 0, w = 0, h = 0;
};

// Largest rectangle with the source aspect ratio that fits the canvas, centered.
Rect fitRect(std::uint32_t srcW, std::uint32_t srcH, std::uint32_t canvasW, std::uint32_t canvasH);

class Compositor {
public:
	Compositor() = default;
	Compositor(const Compositor &) = delete;
	Compositor &operator=(const Compositor &) = delete;
	~Compositor(); // releases GPU objects (enters the graphics context)

	// Renders `source` offscreen at its native size. Returns nullptr if the
	// source has no frame yet. The texture stays valid until the next call
	// with the same slot.
	gs_texture_t *renderSource(int slot, obs_source_t *source, std::uint32_t &outW, std::uint32_t &outH);

	// Draws a premultiplied texture with opacity and optional tint.
	void drawTexture(gs_texture_t *tex, const Rect &r, float opacity, const Color *tint = nullptr);

	// Draws a full rectangle of `color` (straight alpha) multiplied by opacity.
	void drawColor(const Rect &r, Color color, float opacity);

	// Convenience: render + draw fitted into the canvas.
	void drawSourceFitted(int slot, obs_source_t *source, std::uint32_t canvasW, std::uint32_t canvasH,
			      float opacity);

	static constexpr int kSlots = 6;

private:
	bool ensureEffect();

	gs_effect_t *effect_ = nullptr;
	gs_eparam_t *pImage_ = nullptr;
	gs_eparam_t *pOpacity_ = nullptr;
	gs_eparam_t *pTint_ = nullptr;
	gs_eparam_t *pTintAmount_ = nullptr;
	bool effectFailed_ = false;
	gs_texrender_t *slots_[kSlots] = {};
};

} // namespace sp::render
