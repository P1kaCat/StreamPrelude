// SPDX-License-Identifier: GPL-2.0-or-later
#include "rendering/compositor.hpp"

#include <algorithm>

#include <graphics/matrix4.h>
#include <graphics/vec4.h>
#include <obs-module.h>
#include <plugin-support.h>

namespace sp::render {

Rect fitRect(std::uint32_t srcW, std::uint32_t srcH, std::uint32_t canvasW, std::uint32_t canvasH)
{
	Rect r;
	if (!srcW || !srcH || !canvasW || !canvasH)
		return r;
	const float sx = static_cast<float>(canvasW) / srcW;
	const float sy = static_cast<float>(canvasH) / srcH;
	const float s = std::min(sx, sy);
	r.w = srcW * s;
	r.h = srcH * s;
	r.x = (canvasW - r.w) * 0.5f;
	r.y = (canvasH - r.h) * 0.5f;
	return r;
}

Compositor::~Compositor()
{
	obs_enter_graphics();
	for (auto &tr : slots_) {
		gs_texrender_destroy(tr);
		tr = nullptr;
	}
	gs_effect_destroy(effect_);
	effect_ = nullptr;
	obs_leave_graphics();
}

bool Compositor::ensureEffect()
{
	if (effect_)
		return true;
	if (effectFailed_)
		return false;
	char *path = obs_module_file("effects/prelude.effect");
	if (path) {
		char *errors = nullptr;
		effect_ = gs_effect_create_from_file(path, &errors);
		if (!effect_)
			obs_log(LOG_ERROR, "Failed to load compositing effect: %s", errors ? errors : "(unknown)");
		bfree(errors);
		bfree(path);
	}
	if (!effect_) {
		effectFailed_ = true;
		return false;
	}
	pImage_ = gs_effect_get_param_by_name(effect_, "image");
	pOpacity_ = gs_effect_get_param_by_name(effect_, "opacity");
	pTint_ = gs_effect_get_param_by_name(effect_, "tint");
	pTintAmount_ = gs_effect_get_param_by_name(effect_, "tint_amount");
	return true;
}

gs_texture_t *Compositor::renderSource(int slot, obs_source_t *source, std::uint32_t &outW, std::uint32_t &outH)
{
	outW = outH = 0;
	if (!source || slot < 0 || slot >= kSlots)
		return nullptr;
	const std::uint32_t cx = obs_source_get_width(source);
	const std::uint32_t cy = obs_source_get_height(source);
	if (!cx || !cy)
		return nullptr;

	if (!slots_[slot])
		slots_[slot] = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_texrender_t *tr = slots_[slot];
	gs_texrender_reset(tr);
	if (!gs_texrender_begin(tr, cx, cy))
		return nullptr;

	struct vec4 clear;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, static_cast<float>(cx), 0.0f, static_cast<float>(cy), -100.0f, 100.0f);

	// Separate alpha blending yields a premultiplied result.
	gs_blend_state_push();
	gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_video_render(source);
	gs_blend_state_pop();
	gs_texrender_end(tr);

	outW = cx;
	outH = cy;
	return gs_texrender_get_texture(tr);
}

void Compositor::drawTexture(gs_texture_t *tex, const Rect &r, float opacity, const Color *tint)
{
	if (!tex || opacity <= 0.0f || r.w <= 0.0f || r.h <= 0.0f || !ensureEffect())
		return;

	gs_effect_set_texture(pImage_, tex);
	gs_effect_set_float(pOpacity_, std::clamp(opacity, 0.0f, 1.0f));
	struct vec4 t;
	if (tint) {
		vec4_set(&t, tint->r() / 255.0f, tint->g() / 255.0f, tint->b() / 255.0f, 1.0f);
		gs_effect_set_float(pTintAmount_, 1.0f);
	} else {
		vec4_zero(&t);
		gs_effect_set_float(pTintAmount_, 0.0f);
	}
	gs_effect_set_vec4(pTint_, &t);

	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_matrix_push();
	gs_matrix_translate3f(r.x, r.y, 0.0f);
	while (gs_effect_loop(effect_, "Draw"))
		gs_draw_sprite(tex, 0, static_cast<std::uint32_t>(r.w + 0.5f), static_cast<std::uint32_t>(r.h + 0.5f));
	gs_matrix_pop();
	gs_blend_state_pop();
}

void Compositor::drawColor(const Rect &r, Color color, float opacity)
{
	const float a = (color.a() / 255.0f) * std::clamp(opacity, 0.0f, 1.0f);
	if (a <= 0.0f || r.w <= 0.0f || r.h <= 0.0f)
		return;
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *pColor = gs_effect_get_param_by_name(solid, "color");
	struct vec4 c;
	vec4_set(&c, color.r() / 255.0f, color.g() / 255.0f, color.b() / 255.0f, a);
	gs_effect_set_vec4(pColor, &c);

	gs_blend_state_push();
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
	gs_matrix_push();
	gs_matrix_translate3f(r.x, r.y, 0.0f);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(nullptr, 0, static_cast<std::uint32_t>(r.w + 0.5f), static_cast<std::uint32_t>(r.h + 0.5f));
	gs_matrix_pop();
	gs_blend_state_pop();
}

void Compositor::drawSourceFitted(int slot, obs_source_t *source, std::uint32_t canvasW, std::uint32_t canvasH,
				  float opacity)
{
	if (opacity <= 0.0f)
		return;
	std::uint32_t w = 0, h = 0;
	gs_texture_t *tex = renderSource(slot, source, w, h);
	if (!tex)
		return;
	drawTexture(tex, fitRect(w, h, canvasW, canvasH), opacity);
}

} // namespace sp::render
