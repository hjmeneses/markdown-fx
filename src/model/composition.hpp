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

#include "fx-config.hpp"
#include "layer-anim.hpp"
#include "render/layer-style.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace mdfx {

constexpr int kSchemaVersion = 1;
constexpr size_t kMaxLayers = 128;
constexpr size_t kMaxSourceBytes = 256 * 1024;
constexpr uint32_t kMaxCanvasSize = 8192;

struct LayerRect {
	double x = 0.0;
	double y = 0.0;
	double width = 600.0;
	double height = 160.0;

	bool operator==(const LayerRect &) const = default;
};

struct Layer {
	std::string id;
	std::string name = "Capa";
	std::string markdown;
	LayerRect rect;
	LayerStyle style;
	double opacity = 1.0;
	bool visible = true;
	bool locked = false;
	std::string group_id; // empty = null
	// PowerPoint-style prompt shown in the dock while markdown is empty: "title", "body" or "".
	std::string placeholder;
	// Played when the source goes live, and when it is hidden with the "Markdown FX: animación"
	// transition or a hotkey
	LayerAnim anim_in;
	LayerAnim anim_out;

	bool operator==(const Layer &) const = default;
};

struct LayerGroup {
	std::string id;
	std::string name = "Grupo";
	bool visible = true;
	bool locked = false;

	bool operator==(const LayerGroup &) const = default;
};

struct Composition {
	int schema_version = kSchemaVersion;
	uint32_t canvas_width = 1920;
	uint32_t canvas_height = 1080;
	RgbaColor background = {0, 0, 0, 0};
	std::vector<Layer> layers;
	std::vector<LayerGroup> groups;

	bool operator==(const Composition &) const = default;
};

std::string rgba_to_hex(const RgbaColor &c);
bool hex_to_rgba(const std::string &hex, RgbaColor &out);

std::string generate_layer_id(const char *prefix = "layer");

bool effective_visible(const Composition &comp, const Layer &layer);
bool effective_locked(const Composition &comp, const Layer &layer);

Composition default_composition(uint32_t width = 1920, uint32_t height = 1080);

Layer make_title_layer(uint32_t canvas_w, uint32_t canvas_h);
Layer make_subtitle_layer(uint32_t canvas_w, uint32_t canvas_h);
Layer make_text_layer(uint32_t canvas_w, uint32_t canvas_h);
Layer make_table_layer(uint32_t canvas_w, uint32_t canvas_h);
// Empty layers for a new source ("Title and Content" layout): the dock shows a prompt, OBS draws nothing.
Layer make_title_placeholder(uint32_t canvas_w, uint32_t canvas_h);
Layer make_body_placeholder(uint32_t canvas_w, uint32_t canvas_h);

bool parse_composition_json(const std::string &json_str, Composition &out, std::string *error = nullptr);
std::string serialize_composition_json(const Composition &comp);

// Finds the first ATX heading line outside fenced code blocks, extracting its validated FxConfig.
// Returns true if a heading was found (out_line = 0-based line index).
bool find_first_heading_fx(const std::string &markdown, int &out_line, FxConfig &out_fx);

// Replaces or appends `{fx=...}` on the specified 0-based ATX heading line without touching other lines.
std::string patch_heading_fx(const std::string &markdown, int line_index, const FxConfig &fx);

} // namespace mdfx
