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

#include <map>
#include <string>
#include <vector>

namespace mdfx {

enum class ColorFx : int {
	None = 0,
	Rainbow = 1,
	Aurora = 2,
};

struct FxConfig {
	bool has_wavy = false;
	ColorFx color_fx = ColorFx::None;
	bool has_pulse = false;
	bool has_glow = false;

	// Defaults matching obs-markdown-fx/fx.js
	float speed = 0.33f;     // [0, 10] cycles/s (0 freezes time accumulator)
	float glow = 0.25f;      // [0, 1]
	float amplitude = 8.0f;  // [0, 64] px
	float frequency = 2.0f;  // [0, 4] waves across heading width
	float phase = 0.0f;      // [0, 1] turns

	bool active() const
	{
		return has_wavy || color_fx != ColorFx::None || has_pulse || has_glow;
	}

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

// Validates an attribute map extracted from `{fx=...}` following the exact chain rules,
// ranges, and defaults from obs-markdown-fx/fx.js:
//   rank 0: wavy (geometry)
//   rank 1: rainbow | aurora (color, mutually exclusive)
//   rank 2: pulse (pulse)
//   rank 3: glow (glow)
FxValidationResult validate_fx_attrs(const std::map<std::string, std::string> &attrs);

// Formats a validated FxConfig back into `{fx=...}`, omitting default parameter values.
std::string format_fx_annotation(const FxConfig &cfg);

// Computes pixel padding needed around a heading box so wavy, pulse, and glow never clip.
int compute_fx_padding(const FxConfig &cfg, int heading_width, int heading_height);

} // namespace mdfx
