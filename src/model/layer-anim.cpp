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
	"none", "fade", "rise", "drop", "slide-left", "slide-right", "pop", "zoom", "wipe", "blur", "typewriter",
};

constexpr std::array<const char *, kAnimUnitCount> kUnitNames = {"layer", "line", "word", "letter"};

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

const char *anim_unit_name(AnimUnit unit)
{
	const int i = static_cast<int>(unit);
	return (i >= 0 && i < kAnimUnitCount) ? kUnitNames[i] : kUnitNames[0];
}

AnimUnit anim_unit_from_name(const std::string &name)
{
	for (int i = 0; i < kAnimUnitCount; ++i) {
		if (name == kUnitNames[i])
			return static_cast<AnimUnit>(i);
	}
	return AnimUnit::Layer;
}

AnimUnit anim_effective_unit(const LayerAnim &anim)
{
	if (anim.kind == AnimKind::Type && anim.unit == AnimUnit::Layer)
		return AnimUnit::Letter;
	return anim.unit;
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
	case AnimKind::Type:
		pose.alpha = static_cast<float>(u);
		break;
	}
	return pose;
}

LayerPose anim_unit_pose(const LayerAnim &anim, bool entering, double elapsed, size_t index, size_t count, double w,
			 double h)
{
	if (!anim.active())
		return LayerPose{};
	const double total = std::max(anim.duration, kMinAnimDuration);
	// Time into the animation; the exit runs the entrance backwards
	double s = elapsed - anim.delay;
	if (!entering)
		s = total - s;

	const double n = static_cast<double>(std::max<size_t>(count, 1));
	const double i = static_cast<double>(std::min(index, count > 0 ? count - 1 : 0));
	LayerAnim piece = anim;
	piece.unit = AnimUnit::Layer;
	if (anim.kind == AnimKind::Type) {
		// A key every total / n seconds; each piece shows up at once (a hint of a fade)
		const double step = total / n;
		piece.kind = AnimKind::Type;
		piece.duration = std::min(0.05, step);
		piece.delay = step * i;
	} else if (count <= 1) {
		piece.delay = 0.0;
	} else {
		// Each piece moves for a share of the total; the starts spread over the rest
		const double share = anim_effective_unit(anim) == AnimUnit::Letter ? 0.3 : 0.45;
		piece.duration = total * share;
		piece.delay = (total - piece.duration) * i / (n - 1.0);
	}
	piece.duration = std::max(piece.duration, 1e-3);
	return anim_pose(piece, true, s, w, h);
}

std::vector<AnimRect> anim_cells(const std::vector<TextRun> &runs, AnimUnit unit, const AnimRect &bounds)
{
	std::vector<AnimRect> cells;
	if (unit == AnimUnit::Layer || runs.empty() || bounds.w <= 0.0f || bounds.h <= 0.0f) {
		cells.push_back(bounds);
		return cells;
	}

	// Lines: runs sorted by their middle, each joining the line it overlaps by half its height
	std::vector<const TextRun *> sorted;
	for (const auto &r : runs) {
		if (r.w > 0.0f && r.h > 0.0f)
			sorted.push_back(&r);
	}
	if (sorted.empty()) {
		cells.push_back(bounds);
		return cells;
	}
	std::stable_sort(sorted.begin(), sorted.end(),
			 [](const TextRun *a, const TextRun *b) { return a->y + a->h * 0.5f < b->y + b->h * 0.5f; });
	struct Line {
		float top, bottom;
		std::vector<const TextRun *> runs;
	};
	std::vector<Line> lines;
	for (const TextRun *r : sorted) {
		if (!lines.empty()) {
			Line &l = lines.back();
			const float overlap = std::min(l.bottom, r->y + r->h) - std::max(l.top, r->y);
			if (overlap >= 0.5f * std::min(r->h, l.bottom - l.top)) {
				l.top = std::min(l.top, r->y);
				l.bottom = std::max(l.bottom, r->y + r->h);
				l.runs.push_back(r);
				continue;
			}
		}
		lines.push_back({r->y, r->y + r->h, {r}});
	}

	const float right = bounds.x + bounds.w;
	const float bottom = bounds.y + bounds.h;
	float band_top = bounds.y;
	for (size_t li = 0; li < lines.size(); ++li) {
		Line &l = lines[li];
		float band_bottom = bottom;
		if (li + 1 < lines.size())
			band_bottom = std::clamp((l.bottom + lines[li + 1].top) * 0.5f, band_top, bottom);
		const float band_h = band_bottom - band_top;

		if (unit == AnimUnit::Line) {
			cells.push_back({bounds.x, band_top, bounds.w, band_h});
		} else {
			std::stable_sort(l.runs.begin(), l.runs.end(),
					 [](const TextRun *a, const TextRun *b) { return a->x < b->x; });
			float left = bounds.x;
			for (size_t ri = 0; ri < l.runs.size(); ++ri) {
				const TextRun *r = l.runs[ri];
				float end = right;
				if (ri + 1 < l.runs.size())
					end = std::clamp((r->x + r->w + l.runs[ri + 1]->x) * 0.5f, left, right);
				if (unit == AnimUnit::Word) {
					cells.push_back({left, band_top, end - left, band_h});
				} else {
					float x = left;
					for (float cut : r->cuts) {
						const float c = std::clamp(cut, x, end);
						cells.push_back({x, band_top, c - x, band_h});
						x = c;
					}
					cells.push_back({x, band_top, end - x, band_h});
				}
				left = end;
			}
		}
		band_top = band_bottom;
	}
	return cells;
}

} // namespace mdfx
