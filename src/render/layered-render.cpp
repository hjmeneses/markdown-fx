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

#include "layered-render.hpp"

#include "contours.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace mdfx {
namespace {

void set_visibility_recursive(const litehtml::element::ptr &el, litehtml::visibility vis)
{
	if (!el)
		return;
	el->css_w().set_visibility(vis);
	for (const auto &ch : el->children())
		set_visibility_recursive(ch, vis);
}

void isolate_element(const litehtml::element::ptr &root, const litehtml::element::ptr &target)
{
	set_visibility_recursive(root, litehtml::visibility_hidden);
	set_visibility_recursive(target, litehtml::visibility_visible);
	for (auto p = target ? target->parent() : nullptr; p; p = p->parent())
		p->css_w().set_visibility(litehtml::visibility_visible);
}

} // namespace

void measure_ink(HeadingSurface &surf)
{
	const auto &bmp = surf.bitmap;
	int x0 = static_cast<int>(bmp.width), y0 = static_cast<int>(bmp.height), x1 = -1, y1 = -1;
	double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
	for (uint32_t y = 0; y < bmp.height; ++y) {
		const uint8_t *row = bmp.bgra.data() + static_cast<size_t>(y) * bmp.width * 4;
		for (uint32_t x = 0; x < bmp.width; ++x) {
			const uint8_t a = row[x * 4 + 3];
			if (a < 24)
				continue;
			x0 = std::min(x0, static_cast<int>(x));
			x1 = std::max(x1, static_cast<int>(x));
			y0 = std::min(y0, static_cast<int>(y));
			y1 = std::max(y1, static_cast<int>(y));
			// premultiplied: summed rgb / summed alpha = alpha-weighted straight color
			sb += row[x * 4 + 0];
			sg += row[x * 4 + 1];
			sr += row[x * 4 + 2];
			sa += a;
		}
	}
	if (x1 < 0)
		return;
	surf.ink_x = x0;
	surf.ink_y = y0;
	surf.ink_w = x1 - x0 + 1;
	surf.ink_h = y1 - y0 + 1;
	auto chan = [&](double v) {
		return static_cast<uint8_t>(std::clamp(v / sa * 255.0, 0.0, 255.0));
	};
	surf.ink_r = chan(sr);
	surf.ink_g = chan(sg);
	surf.ink_b = chan(sb);
}

// trace: traces the glyph outlines (marching squares, contours.c from light-trace) and builds a
// ribbon per outline, as build_ribbons in light-trace with its defaults (clockwise, holes the other
// way so the light follows the edge of the ink, no jitter). Runs on the render worker, once per
// rasterization: the GPU only draws the ribbons.
void trace_outlines(HeadingSurface &surf)
{
	const auto &bmp = surf.bitmap;
	if (!bmp.width || !bmp.height)
		return;
	std::vector<float> values(static_cast<size_t>(bmp.width) * bmp.height);
	for (size_t i = 0; i < values.size(); ++i)
		values[i] = bmp.bgra[i * 4 + 3] / 255.0f;

	lt_contours contours = {};
	if (!lt_trace(values.data(), static_cast<int>(bmp.width), static_cast<int>(bmp.height), 0.5f, 8.0f,
		      &contours)) {
		lt_contours_free(&contours);
		return;
	}

	const float r = trace_line_width(surf.content_h) * 0.5f + 1.5f;
	surf.trace_xy.reserve(contours.num_points * 4);
	surf.trace_t.reserve(contours.num_points * 8);
	for (size_t i = 0; i < contours.num; i++) {
		const lt_contour &c = contours.list[i];
		const lt_point *p = contours.points + c.first;
		const size_t n = c.count - 1; // distinct points (the last one repeats the first)
		if (n < 3)
			continue;
		const auto first = static_cast<uint32_t>(surf.trace_xy.size() / 2);
		for (size_t k = 0; k < c.count; k++) {
			// Normal from the neighbours two points away, to smooth the steps of the tracing
			const size_t kk = k % n;
			const lt_point &a = p[(kk + n - 2) % n], &b = p[(kk + 2) % n];
			const float tx = b.x - a.x, ty = b.y - a.y;
			const float l = std::sqrt(tx * tx + ty * ty);
			const float nx = l > 0.0f ? -ty / l : 0.0f, ny = l > 0.0f ? tx / l : 0.0f;
			surf.trace_xy.insert(surf.trace_xy.end(),
					     {p[k].x + nx * r, p[k].y + ny * r, p[k].x - nx * r, p[k].y - ny * r});
			const auto idx = static_cast<float>(i);
			surf.trace_t.insert(surf.trace_t.end(), {p[k].s, r, c.length, idx, p[k].s, -r, c.length, idx});
		}
		surf.trace_strips.emplace_back(first, static_cast<uint32_t>(c.count * 2));
	}
	lt_contours_free(&contours);
}

bool render_layered_document(litehtml::document_container &container, const MarkdownDocument &md_doc, uint32_t width,
			     uint32_t height, const RasterizeDocFn &rasterize, LayeredRenderOutput &out)
{
	auto doc = litehtml::document::createFromString(md_doc.html.c_str(), &container);
	if (!doc || !doc->root())
		return false;

	doc->render(static_cast<int>(width));

	struct FoundHeading {
		const HeadingAnnotation *ann = nullptr;
		litehtml::element::ptr el;
		litehtml::position pos;
	};
	std::vector<FoundHeading> fx_headings;

	for (const auto &ann : md_doc.headings) {
		if (ann.fx_id < 0 || !ann.fx.active())
			continue;
		const std::string selector = ".mdfx-fx-" + std::to_string(ann.fx_id);
		auto el = doc->root()->select_one(selector);
		if (!el)
			continue;
		const litehtml::position pos = el->get_placement();
		if (pos.width <= 0 || pos.height <= 0)
			continue;
		fx_headings.push_back({&ann, el, pos});
	}

	// Pass 1: static body (FX headings hidden, their layout space preserved)
	for (const auto &fh : fx_headings)
		set_visibility_recursive(fh.el, litehtml::visibility_hidden);

	if (!rasterize(doc, width, height, 0, 0, out.body))
		return false;

	// Pass 2: each FX heading alone, with padding for the effects that spread past its box
	out.headings.clear();
	out.headings.reserve(fx_headings.size());

	for (const auto &fh : fx_headings) {
		isolate_element(doc->root(), fh.el);

		const int pad = compute_fx_padding(fh.ann->fx, fh.pos.width, fh.pos.height);
		const int pad_x = compute_fx_padding_x(fh.ann->fx, fh.pos.width, fh.pos.height);
		const uint32_t bmp_w = static_cast<uint32_t>(std::clamp(fh.pos.width + pad_x * 2, 1, 8192));
		const uint32_t bmp_h = static_cast<uint32_t>(std::clamp(fh.pos.height + pad * 2, 1, 8192));

		HeadingSurface surf;
		surf.fx_id = fh.ann->fx_id;
		surf.draw_x = fh.pos.x - pad_x;
		surf.draw_y = fh.pos.y - pad;
		surf.content_x = pad_x;
		surf.content_y = pad;
		surf.content_w = fh.pos.width;
		surf.content_h = fh.pos.height;
		surf.fx = fh.ann->fx;

		if (rasterize(doc, bmp_w, bmp_h, pad_x - fh.pos.x, pad - fh.pos.y, surf.bitmap)) {
			measure_ink(surf);
			if (surf.fx.has_trace)
				trace_outlines(surf);
			out.headings.push_back(std::move(surf));
		}
	}

	return true;
}

} // namespace mdfx
