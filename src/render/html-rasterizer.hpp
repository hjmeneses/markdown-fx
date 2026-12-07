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

#include "markdown-html.hpp"
#include "model/layer-anim.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mdfx {

struct RenderedBitmap {
	uint32_t width = 0;
	uint32_t height = 0;
	// Tightly packed premultiplied BGRA (4 bytes/pixel, width * height * 4 bytes).
	std::vector<uint8_t> bgra;
};

struct HeadingSurface {
	int fx_id = 0;
	// Top-left draw coordinates of the padded bitmap inside the layer (can be negative due to padding).
	int draw_x = 0;
	int draw_y = 0;
	// Original heading content box inside the padded bitmap.
	int content_x = 0;
	int content_y = 0;
	int content_w = 0;
	int content_h = 0;
	// Tight bounds of the painted glyphs inside the padded bitmap (pill / glass backdrop) and their
	// average straight color (neon halo, hollow outline). ink_w == 0 when nothing was painted.
	int ink_x = 0;
	int ink_y = 0;
	int ink_w = 0;
	int ink_h = 0;
	uint8_t ink_r = 255, ink_g = 255, ink_b = 255;
	FxConfig fx;
	RenderedBitmap bitmap;

	// trace: every glyph outline as a ribbon (light-trace build_ribbons), two vertices per contour
	// point. trace_xy = x, y in bitmap px; trace_t = (position along the outline 0..1, signed
	// distance to it px, outline length px, outline index); strips = (first vertex, vertex count).
	std::vector<float> trace_xy;
	std::vector<float> trace_t;
	std::vector<std::pair<uint32_t, uint32_t>> trace_strips;
};

struct LayeredRenderOutput {
	RenderedBitmap body;
	std::vector<HeadingSurface> headings;
	// Every word as laid out (layer px), for the entrances and exits by line, word or letter
	std::vector<TextRun> runs;
};

// Offscreen HTML/CSS -> premultiplied BGRA renderer built on litehtml. Two backends, chosen at build time
// (MDFX_RENDERER): Direct2D/DirectWrite (d2d-container.cpp, Windows) and QPainter (qt-container.cpp, any OS).
// Must be created, used, and destroyed on the same worker thread.
class HtmlRasterizer {
public:
	HtmlRasterizer();
	~HtmlRasterizer();

	HtmlRasterizer(const HtmlRasterizer &) = delete;
	HtmlRasterizer &operator=(const HtmlRasterizer &) = delete;

	bool initialize();
	void shutdown();

	bool render_layered(const MarkdownDocument &md_doc, uint32_t width, uint32_t height, LayeredRenderOutput &out);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace mdfx
