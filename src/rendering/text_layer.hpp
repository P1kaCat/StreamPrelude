// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - countdown / overtime text rendered through a private OBS text
// source (GDI+ on Windows, FreeType 2 elsewhere), composited by the plugin
// with its own opacity, shadow, scale and animations.
#pragma once

#include <cstdint>
#include <string>

#include <obs.h>

#include "core/settings.hpp"
#include "rendering/compositor.hpp"

namespace sp::render {

class TextLayer {
public:
	TextLayer(obs_source_t *parent, const char *role);
	~TextLayer();
	TextLayer(const TextLayer &) = delete;
	TextLayer &operator=(const TextLayer &) = delete;

	// Updates the child only when text or style actually changed.
	void set(const std::string &text, const TextStyle &style, Color color);
	obs_source_t *source() const { return child_; }

	std::uint32_t width() const;
	std::uint32_t height() const;

	// Draws anchored in a canvas according to style position/alignment/margins.
	void drawAnchored(Compositor &comp, int slot, const TextStyle &style, std::uint32_t canvasW,
			  std::uint32_t canvasH, float opacity, float scale);
	// Draws at the origin (independent countdown source).
	void drawAtOrigin(Compositor &comp, int slot, const TextStyle &style, float opacity, float scale);

	// Bounds of the text including shadow, at scale 1 * style.scale.
	std::uint32_t boundsWidth(const TextStyle &style) const;
	std::uint32_t boundsHeight(const TextStyle &style) const;

private:
	void draw(Compositor &comp, int slot, const TextStyle &style, float x, float y, float opacity, float scale);

	obs_source_t *parent_ = nullptr;
	obs_source_t *child_ = nullptr;
	bool gdiplus_ = false;
	std::string lastText_;
	std::string lastStyleKey_;
};

} // namespace sp::render
