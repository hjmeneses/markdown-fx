/*
Markdown FX
Copyright (C) 2026 hjmeneses

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mdfx {

enum class ColorFx : int {
	None = 0,
	Rainbow = 1,
	Aurora = 2,
	Crystal = 3,  // letters made of glass that refract the scene under the source (live-glass)
	Gradient = 4, // the user's own colors (FxConfig::colors) along FxConfig::angle
};

enum class BackdropFx : int {
	None = 0,
	Pill = 1, // rounded solid background behind the ink
	// Glass panel: refracts and blurs the scene under the source (live-glass); where there is no
	// scene behind (dock preview, projector of the source alone) it falls back to a frosted tint
	Glass = 2,
	Squircle = 3, // solid background with superellipse corners (shape from obs-squircle)
};

// Effect chain of a heading, in its fixed order (one effect per group):
//   rank 0 geometry: wavy | glitch
//   rank 1 color:    rainbow | aurora | crystal | gradient
//   rank 2 hollow    (outline only)
//   rank 3 pulse
//   rank 4 echo      (trailing copies)
//   rank 5 light:    glow | neon
//   rank 6 flare     (anamorphic streak, from jjanamorphic-lens)
//   rank 7 trace     (light running along every outline, from light-trace)
//   rank 8 lift      (floating soft shadow)
//   rank 9 backdrop: pill | glass | squircle
// At most kMaxFxEffects per heading.
constexpr int kMaxFxEffects = 6;

struct FxConfig {
	bool has_wavy = false;
	bool has_glitch = false;
	ColorFx color_fx = ColorFx::None;
	bool has_hollow = false;
	bool has_pulse = false;
	bool has_echo = false;
	bool has_glow = false;
	bool has_neon = false;
	bool has_flare = false;
	bool has_trace = false;
	bool has_lift = false;
	BackdropFx backdrop = BackdropFx::None;

	float speed = 0.33f;       // [0, 10] cycles/s (0 freezes time accumulator)
	float glow = 0.25f;        // [0, 1] glow and neon strength
	float amplitude = 8.0f;    // [0, 64] px
	float frequency = 2.0f;    // [0, 4] waves across heading width
	float phase = 0.0f;        // [0, 1] turns
	float glitch = 0.5f;       // [0, 1]
	float stroke = 2.0f;       // [0.5, 12] px outline width (hollow)
	float echo = 10.0f;        // [0, 64] px distance between echo copies
	float shadow = 0.5f;       // [0, 1] lift shadow strength
	uint32_t bg = 0x000000B3u; // 0xRRGGBBAA pill / glass / squircle tint
	float blur = 10.0f;        // [0, 40] scene px, glass and crystal
	float refraction = 40.0f;  // [-100, 100] scene px bent at the bevel, glass and crystal
	float flare = 0.6f;        // [0, 1] strength of the anamorphic streak
	float trail = 0.3f;        // [0.05, 1] lit fraction of each outline behind the traced light
	// gradient: 2 to 4 colors 0xRRGGBBAA spread over the letters along angle (degrees: 0 = left to right,
	// 90 = top to bottom); flow scrolls it in cycles/s, on its own clock (0 = still)
	std::array<uint32_t, 4> colors = {0xFF4FD8FFu, 0x7C3AEDFFu, 0x22D3EEFFu, 0x22D3EEFFu};
	int color_count = 3;
	float angle = 0.0f; // [0, 360]
	float flow = 0.0f;  // [-2, 2]

	bool active() const
	{
		return has_wavy || has_glitch || color_fx != ColorFx::None || has_hollow || has_pulse || has_echo ||
		       has_glow || has_neon || has_flare || has_trace || has_lift || backdrop != BackdropFx::None;
	}
	int count() const
	{
		return int(has_wavy) + int(has_glitch) + int(color_fx != ColorFx::None) + int(has_hollow) +
		       int(has_pulse) + int(has_echo) + int(has_glow) + int(has_neon) + int(has_flare) +
		       int(has_trace) + int(has_lift) + int(backdrop != BackdropFx::None);
	}
	bool animated() const
	{
		return has_wavy || has_glitch || color_fx == ColorFx::Rainbow || color_fx == ColorFx::Aurora ||
		       has_pulse || has_trace;
	}
	// Needs the offscreen passes (blur / composite) instead of a single direct draw
	bool needs_composite() const
	{
		return ((has_glow || has_neon) && glow > 0.0f) || has_lift || has_echo ||
		       backdrop != BackdropFx::None || color_fx == ColorFx::Crystal || (has_flare && flare > 0.0f);
	}
	// Reads the scene under the source (glass panel or crystal letters)
	bool needs_scene() const { return color_fx == ColorFx::Crystal || backdrop == BackdropFx::Glass; }

	bool operator==(const FxConfig &) const = default;
};

struct FxDiagnostic {
	std::string level; // "warn" or "info"
	std::string message;
};

struct FxValidationResult {
	FxConfig config;
	std::vector<FxDiagnostic> diags;
};

// Validates an attribute map extracted from `{fx=...}`: effects in chain order, one per group,
// parameters in range (out-of-range values fall back to their default with a warning).
FxValidationResult validate_fx_attrs(const std::map<std::string, std::string> &attrs);

// Effect names of the chain in order, e.g. {"wavy", "rainbow", "glow"}.
std::vector<std::string> fx_chain_names(const FxConfig &cfg);

// Formats a validated FxConfig back into `{fx=...}`, omitting default parameter values.
std::string format_fx_annotation(const FxConfig &cfg);

// Computes pixel padding needed around a heading box so no effect clips (top and bottom).
int compute_fx_padding(const FxConfig &cfg, int heading_width, int heading_height);
// Same on the left and right: at least compute_fx_padding, more for the flare streak.
int compute_fx_padding_x(const FxConfig &cfg, int heading_width, int heading_height);

// Sizes that scale with the heading box height (px), shared by the padding and the GPU passes
float flare_length_px(int heading_height);  // falloff length of the flare streak
float trace_glow_sigma(int heading_height); // blur of the traced light's glow
float trace_line_width(int heading_height); // core line of the traced light

} // namespace mdfx
