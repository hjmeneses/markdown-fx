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

#include "layer-anim.hpp"

#include <algorithm>
#include <cmath>

namespace mdfx {

namespace {

constexpr std::array<const char *, kAnimKindCount> kNames = {
	"none", "fade", "rise", "drop", "slide-left", "slide-right", "pop", "zoom", "wipe", "blur",
};

double ease_out_cubic(double u)
{
	const double r = 1.0 - u;
	return 1.0 - r * r * r;
}

// Overshoots a little past 1 before settling (pop)
double ease_out_back(double u)
{
	constexpr double c1 = 1.70158;
	constexpr double c3 = c1 + 1.0;
	const double r = u - 1.0;
	return 1.0 + c3 * r * r * r + c1 * r * r;
}

} // namespace

const char *anim_kind_name(AnimKind kind)
{
	const int i = static_cast<int>(kind);
	return (i >= 0 && i < kAnimKindCount) ? kNames[i] : kNames[0];
}

AnimKind anim_kind_from_name(const std::string &name)
{
	for (int i = 0; i < kAnimKindCount; ++i) {
		if (name == kNames[i])
			return static_cast<AnimKind>(i);
	}
	return AnimKind::None;
}

LayerPose anim_pose(const LayerAnim &anim, bool entering, double elapsed, double w, double h)
{
	LayerPose pose;
	if (!anim.active())
		return pose;

	const double dur = std::max(anim.duration, kMinAnimDuration);
	double u = std::clamp((elapsed - anim.delay) / dur, 0.0, 1.0);
	// The exit is the entrance played backwards
	if (!entering)
		u = 1.0 - u;
	if (u >= 1.0)
		return pose;

	const double v = ease_out_cubic(u);
	const double hidden = 1.0 - v;
	const double dy = std::clamp(0.5 * h, 30.0, 140.0);
	const double dx = std::clamp(0.3 * w, 60.0, 400.0);

	switch (anim.kind) {
	case AnimKind::None:
		break;
	case AnimKind::Fade:
		pose.alpha = static_cast<float>(v);
		break;
	case AnimKind::Rise:
		pose.alpha = static_cast<float>(v);
		pose.ty = static_cast<float>(hidden * dy);
		break;
	case AnimKind::Drop:
		pose.alpha = static_cast<float>(v);
		pose.ty = static_cast<float>(-hidden * dy);
		break;
	case AnimKind::SlideLeft:
		pose.alpha = static_cast<float>(v);
		pose.tx = static_cast<float>(hidden * dx);
		break;
	case AnimKind::SlideRight:
		pose.alpha = static_cast<float>(v);
		pose.tx = static_cast<float>(-hidden * dx);
		break;
	case AnimKind::Pop:
		pose.alpha = static_cast<float>(std::min(1.0, 2.0 * v));
		pose.scale = static_cast<float>(std::max(0.0, 0.3 + 0.7 * ease_out_back(u)));
		break;
	case AnimKind::Zoom:
		pose.alpha = static_cast<float>(v);
		pose.scale = static_cast<float>(1.0 + 0.3 * hidden);
		break;
	case AnimKind::Wipe:
		pose.reveal = static_cast<float>(v);
		break;
	case AnimKind::Blur:
		pose.alpha = static_cast<float>(std::min(1.0, 1.5 * v));
		pose.blur = static_cast<float>(hidden * std::clamp(0.08 * h, 8.0, 32.0));
		break;
	}
	return pose;
}

} // namespace mdfx
