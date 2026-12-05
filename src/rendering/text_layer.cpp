// SPDX-License-Identifier: GPL-2.0-or-later
#include "rendering/text_layer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace sp::render {

namespace {

const char *textSourceId(bool &isGdiplus)
{
#ifdef _WIN32
	if (const char *id = obs_get_latest_input_type_id("text_gdiplus")) {
		isGdiplus = true;
		return id;
	}
#endif
	isGdiplus = false;
	if (const char *id = obs_get_latest_input_type_id("text_ft2_source"))
		return id;
	return "text_ft2_source";
}

std::string styleKey(const TextStyle &s, Color color)
{
	std::ostringstream k;
	k << s.fontFamily << '|' << s.fontSize << '|' << s.bold << s.italic << '|' << color.argb << '|' << s.outline
	  << s.outlineSize << '|' << s.outlineColor.argb << '|' << s.gradient << s.gradientColor.argb << '|'
	  << static_cast<int>(s.align);
	return k.str();
}

const char *alignName(TextAlign a)
{
	switch (a) {
	case TextAlign::Left:
		return "left";
	case TextAlign::Right:
		return "right";
	default:
		return "center";
	}
}

} // namespace

TextLayer::TextLayer(obs_source_t *parent, const char *role) : parent_(parent)
{
	const char *id = textSourceId(gdiplus_);
	const std::string name = std::string("streamprelude-") + role + "-" + obs_source_get_name(parent);
	child_ = obs_source_create_private(id, name.c_str(), nullptr);
	if (child_)
		obs_source_add_active_child(parent_, child_);
}

TextLayer::~TextLayer()
{
	if (child_) {
		obs_source_remove_active_child(parent_, child_);
		obs_source_release(child_);
		child_ = nullptr;
	}
}

void TextLayer::set(const std::string &text, const TextStyle &style, Color color)
{
	if (!child_)
		return;
	const std::string key = styleKey(style, color);
	if (text == lastText_ && key == lastStyleKey_)
		return;
	lastText_ = text;
	lastStyleKey_ = key;

	obs_data_t *s = obs_data_create();
	obs_data_t *font = obs_data_create();
	obs_data_set_string(font, "face", style.fontFamily.c_str());
	obs_data_set_int(font, "size", style.fontSize);
	std::uint32_t flags = 0;
	if (style.bold)
		flags |= OBS_FONT_BOLD;
	if (style.italic)
		flags |= OBS_FONT_ITALIC;
	obs_data_set_int(font, "flags", flags);
	obs_data_set_string(font, "style", style.bold ? (style.italic ? "Bold Italic" : "Bold")
						      : (style.italic ? "Italic" : "Regular"));
	obs_data_set_obj(s, "font", font);
	obs_data_release(font);
	obs_data_set_string(s, "text", text.c_str());

	// Opacity is applied by the compositor, so the text is rendered opaque.
	const Color opaque{color.argb | 0xFF000000u};
	const Color gradient{style.gradientColor.argb | 0xFF000000u};
	if (gdiplus_) {
		obs_data_set_int(s, "color", opaque.toObsAbgr() & 0xFFFFFFu);
		obs_data_set_int(s, "opacity", 100);
		obs_data_set_bool(s, "gradient", style.gradient);
		obs_data_set_int(s, "gradient_color", gradient.toObsAbgr() & 0xFFFFFFu);
		obs_data_set_int(s, "gradient_opacity", 100);
		obs_data_set_double(s, "gradient_dir", 90.0);
		obs_data_set_bool(s, "outline", style.outline);
		obs_data_set_int(s, "outline_size", std::clamp(style.outlineSize, 1, 20));
		obs_data_set_int(s, "outline_color", style.outlineColor.toObsAbgr() & 0xFFFFFFu);
		obs_data_set_int(s, "outline_opacity", static_cast<int>(style.outlineColor.a() * 100 / 255));
		obs_data_set_string(s, "align", alignName(style.align));
		obs_data_set_string(s, "valign", "center");
	} else {
		obs_data_set_int(s, "color1", opaque.toObsAbgr());
		obs_data_set_int(s, "color2", style.gradient ? gradient.toObsAbgr() : opaque.toObsAbgr());
		obs_data_set_bool(s, "outline", style.outline);
		obs_data_set_bool(s, "drop_shadow", false); // shadow drawn by the compositor
	}
	obs_source_update(child_, s);
	obs_data_release(s);
}

std::uint32_t TextLayer::width() const
{
	return child_ ? obs_source_get_width(child_) : 0;
}

std::uint32_t TextLayer::height() const
{
	return child_ ? obs_source_get_height(child_) : 0;
}

std::uint32_t TextLayer::boundsWidth(const TextStyle &style) const
{
	const double w = width() * style.scale + (style.shadow ? std::abs(style.shadowOffsetX) * style.scale : 0);
	return static_cast<std::uint32_t>(std::ceil(w));
}

std::uint32_t TextLayer::boundsHeight(const TextStyle &style) const
{
	const double h = height() * style.scale + (style.shadow ? std::abs(style.shadowOffsetY) * style.scale : 0);
	return static_cast<std::uint32_t>(std::ceil(h));
}

void TextLayer::draw(Compositor &comp, int slot, const TextStyle &style, float x, float y, float opacity, float scale)
{
	if (opacity <= 0.0f || !child_)
		return;
	std::uint32_t w = 0, h = 0;
	gs_texture_t *tex = comp.renderSource(slot, child_, w, h);
	if (!tex)
		return;
	const float sw = w * scale;
	const float sh = h * scale;
	const float baseOpacity = static_cast<float>(style.opacity) * opacity;
	if (style.shadow && style.shadowColor.a() > 0) {
		const Rect sr{x + style.shadowOffsetX * scale, y + style.shadowOffsetY * scale, sw, sh};
		comp.drawTexture(tex, sr, baseOpacity * (style.shadowColor.a() / 255.0f), &style.shadowColor);
	}
	comp.drawTexture(tex, Rect{x, y, sw, sh}, baseOpacity);
}

void TextLayer::drawAnchored(Compositor &comp, int slot, const TextStyle &style, std::uint32_t canvasW,
			     std::uint32_t canvasH, float opacity, float scale)
{
	const float s = static_cast<float>(style.scale) * scale;
	const float w = width() * s;
	const float h = height() * s;
	const float ax = static_cast<float>(style.positionX) * canvasW;
	const float ay = static_cast<float>(style.positionY) * canvasH;
	float x = ax - w * 0.5f;
	if (style.align == TextAlign::Left)
		x = ax + style.marginX;
	else if (style.align == TextAlign::Right)
		x = ax - w - style.marginX;
	else
		x += style.marginX;
	const float y = ay - h * 0.5f + style.marginY;
	draw(comp, slot, style, x, y, opacity, s);
}

void TextLayer::drawAtOrigin(Compositor &comp, int slot, const TextStyle &style, float opacity, float scale)
{
	const float s = static_cast<float>(style.scale);
	// Animated scale grows around the center of the static bounds.
	const float w = width() * s;
	const float h = height() * s;
	const float x = (w - w * scale) * 0.5f;
	const float y = (h - h * scale) * 0.5f;
	draw(comp, slot, style, x, y, opacity, s * scale);
}

} // namespace sp::render
