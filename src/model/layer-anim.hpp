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
#include <vector>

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
	Type,       // typewriter: one piece after another, no movement (by letter unless set otherwise)
};

constexpr int kAnimKindCount = 11;

// What moves: the whole layer, or each line, word or letter on its own, one after another
enum class AnimUnit {
	Layer = 0,
	Line,
	Word,
	Letter,
};

constexpr int kAnimUnitCount = 4;

struct LayerAnim {
	AnimKind kind = AnimKind::None;
	double duration = 0.6; // seconds
	double delay = 0.0;    // seconds after the trigger
	AnimUnit unit = AnimUnit::Layer;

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
const char *anim_unit_name(AnimUnit unit);
AnimUnit anim_unit_from_name(const std::string &name);

// The unit that actually moves: the typewriter of a whole layer types it letter by letter
AnimUnit anim_effective_unit(const LayerAnim &anim);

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

// Pose of piece `index` of `count` (reading order), w x h px, when the layer animates by line, word
// or letter. The pieces start one after another and the last one ends at delay + duration, so a
// layer takes as long whatever its unit; the exit is the entrance backwards (the last piece in is
// the first one out).
LayerPose anim_unit_pose(const LayerAnim &anim, bool entering, double elapsed, size_t index, size_t count, double w,
			 double h);

struct AnimRect {
	float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// A word as laid out in the layer (layer px), with the x of the borders between its letters
struct TextRun {
	float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
	std::vector<float> cuts;
};

// Splits `bounds` (everything the layer paints) into the pieces that move, in reading order. The
// pieces cover it all without overlap: each line takes the band around it, each word the stretch up
// to halfway to its neighbours, so whatever is not text (glow, bullets, borders) moves with the
// nearest piece and the layer at rest is exactly the layer. Layer unit, or no text: one piece.
std::vector<AnimRect> anim_cells(const std::vector<TextRun> &runs, AnimUnit unit, const AnimRect &bounds);

} // namespace mdfx
