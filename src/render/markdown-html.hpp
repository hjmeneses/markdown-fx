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

#include "layer-style.hpp"
#include "model/fx-config.hpp"

#include <map>
#include <string>
#include <vector>

namespace mdfx {

struct HeadingAnnotation {
	int fx_id = -1; // >= 0 when this heading has active GPU FX and a `.mdfx-fx-{fx_id}` class
	int line = 0;
	int level = 1;
	std::string text;
	std::map<std::string, std::string> attrs;
	FxConfig fx;
	std::vector<FxDiagnostic> diags;
};

struct MarkdownDocument {
	std::string html;
	std::vector<HeadingAnnotation> headings;
};

// Converts Markdown (GFM: tables, strikethrough, tasklists, raw HTML literal) to a full HTML+CSS
// document styled according to LayerStyle, stripping `{fx=...}` annotations from ATX headings,
// tagging FX headings with `.mdfx-fx` / `.mdfx-fx-{id}`, and validating their FX chain.
MarkdownDocument build_markdown_html(const std::string &markdown, const LayerStyle &style, uint32_t width,
				     uint32_t height);

} // namespace mdfx
