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
#include <string>

namespace mdfx {

// Entrance / exit animation of a whole layer. An exit plays its kind backwards: "rise" comes in from
// below and leaves the same way it came.
enum class AnimKind {
	None = 0,
	Fade,       // opacity
	Rise,       // from below
	Drop,       // from above
	SlideLeft,  // from the right, moving left
	SlideRight, // from the left, moving right
	Pop,        // grows with a little overshoot
	Zoom,       // shrinks into place from slightly larger
	Wipe,       // revealed left to right
	Blur,       // comes into focus
};

constexpr int kAnimKindCount = 10;

struct LayerAnim {
	AnimKind kind = AnimKind::None;
	double duration = 0.6; // seconds
	double delay = 0.0;    // seconds after the trigger

	bool active() const { return kind != AnimKind::None; }
	double end() const { return active() ? delay + duration : 0.0; }

	bool operator==(const LayerAnim &) const = default;
};

constexpr double kMinAnimDuration = 0.05;
constexpr double kMaxAnimDuration = 10.0;
constexpr double kMaxAnimDelay = 30.0;

// Name used in the composition JSON ("fade", "slide-left"...) and back; unknown names are None
const char *anim_kind_name(AnimKind kind);
AnimKind anim_kind_from_name(const std::string &name);

// How a layer looks at one moment of its animation
struct LayerPose {
	float alpha = 1.0f;
	float tx = 0.0f, ty = 0.0f; // px
	float scale = 1.0f;         // around the layer center
	float reveal = 1.0f;        // wipe: visible fraction of the layer width, from the left
	float blur = 0.0f;          // px

	bool at_rest() const
	{
		return alpha >= 1.0f && tx == 0.0f && ty == 0.0f && scale == 1.0f && reveal >= 1.0f && blur <= 0.0f;
	}
};

// Pose of a layer w x h px, `elapsed` seconds after the trigger. entering = false plays the exit.
LayerPose anim_pose(const LayerAnim &anim, bool entering, double elapsed, double w, double h);

} // namespace mdfx
