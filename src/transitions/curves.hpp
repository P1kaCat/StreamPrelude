// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - pure transition math (video opacities and audio gains).
#pragma once

#include "core/settings.hpp"

namespace sp {

double clamp01(double v) noexcept;
double smoothstep(double t) noexcept;

// Progress 0..1 of a transition that started at `start` and lasts `duration`.
double progress(Nanos elapsedSinceStart, Nanos duration) noexcept;

struct VisualMix {
	double intro = 1.0;    // opacity of the intro layer
	double overtime = 0.0; // opacity of the overtime layer (drawn on top)
	double black = 0.0;    // opacity of a black layer drawn between them
};

VisualMix visualMix(VisualTransition type, double t) noexcept;

struct AudioMix {
	double intro = 1.0;
	double overtime = 0.0;
};

// Equal-power crossfade for Fade/Crossfade, dip for FadeToBlack, instant for Cut.
AudioMix audioCrossfade(VisualTransition type, double t) noexcept;

// Linear gain ramp helpers (0 -> 1 fade in, 1 -> 0 fade out).
double fadeInGain(Nanos sinceStart, Nanos duration) noexcept;
double fadeOutGain(Nanos sinceStart, Nanos duration) noexcept;

// Final per-layer gains for the audio renderer, already multiplied by the
// volume settings and the master volume.
struct LayerGains {
	double intro = 0.0;
	double overtime = 0.0;
	double music = 0.0;
};

struct AudioPhase {
	bool introAudible = false;    // intro layer present
	bool overtimeAudible = false; // overtime layer present
	Nanos sinceIntroStart = 0;
	double overtimeBlend = 0.0;   // 0..1 progress of the intro->overtime transition
	bool fadingOut = false;       // going live
	Nanos sinceFadeOutStart = 0;
};

LayerGains computeLayerGains(const AudioSettings &audio, VisualTransition transition, const AudioPhase &phase) noexcept;

} // namespace sp
