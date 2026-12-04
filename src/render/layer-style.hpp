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

#include <cstdint>
#include <string>

namespace mdfx {

struct RgbaColor {
	uint8_t r = 255;
	uint8_t g = 255;
	uint8_t b = 255;
	uint8_t a = 255;

	bool operator==(const RgbaColor &) const = default;
};

struct LayerStyle {
	std::string font_family = "Segoe UI";
	int font_size = 48;
	int font_weight = 700;
	bool italic = false;
	RgbaColor foreground = {255, 255, 255, 255};
	double line_height = 1.2;
	std::string align = "left"; // "left", "center", "right", "justify"

	bool operator==(const LayerStyle &) const = default;
};

struct LayerRenderRequest {
	std::string layer_id;
	uint64_t generation = 0;
	uint32_t width = 1920;
	uint32_t height = 1080;
	std::string markdown;
	LayerStyle style;
};

} // namespace mdfx
