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

// Backend-independent part of HtmlRasterizer::render_layered: lays out the document once, then
// rasterizes the static body and every FX heading on its own padded bitmap. Each backend supplies
// only "draw this document into a BGRA bitmap of this size at this offset".

#include "html-rasterizer.hpp"

#include <litehtml.h>

#include <functional>

namespace mdfx {

using RasterizeDocFn = std::function<bool(const litehtml::document::ptr &doc, uint32_t bmp_w, uint32_t bmp_h,
					  int draw_offset_x, int draw_offset_y, RenderedBitmap &out)>;

bool render_layered_document(litehtml::document_container &container, const MarkdownDocument &md_doc, uint32_t width,
			     uint32_t height, const RasterizeDocFn &rasterize, LayeredRenderOutput &out);

// Tight ink bounds and alpha-weighted average straight color of a premultiplied BGRA heading bitmap.
void measure_ink(HeadingSurface &surf);

// trace: outlines of the glyphs in surf.bitmap as ribbons (fills trace_xy, trace_t, trace_strips).
void trace_outlines(HeadingSurface &surf);

} // namespace mdfx
