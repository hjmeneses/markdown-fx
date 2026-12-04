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

#include "composition.hpp"

#include <optional>
#include <string>
#include <vector>

namespace mdfx {

// How a template card draws its preview (the dock paints it; no rendering here).
struct TemplatePreview {
	std::string title;
	std::string title_family;
	int title_weight = 700;
	bool title_italic = false;
	std::string subtitle; // optional second line
	std::string subtitle_family;
	ColorFx color = ColorFx::None;
	bool wavy = false;
	bool glow = false;
	RgbaColor title_color = {255, 255, 255, 255};
	RgbaColor tint = {40, 40, 56, 255}; // card background
	std::string align = "center";       // "left" or "center"
};

struct TemplateResult {
	std::vector<Layer> layers;
	std::optional<LayerGroup> group; // set when the template inserts several layers as a group
};

struct TextTemplate {
	std::string id;
	std::string name_key; // locale key
	TemplatePreview preview;
	// Google Fonts the template uses (downloaded when it is inserted or previewed)
	std::vector<std::string> fonts;
	TemplateResult (*build)(uint32_t canvas_w, uint32_t canvas_h);
};

const std::vector<TextTemplate> &text_templates();

} // namespace mdfx
