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

#include "composition.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <unordered_set>

namespace mdfx {
namespace {

using json = nlohmann::json;

double clamp_d(double v, double lo, double hi, double def)
{
	if (!std::isfinite(v))
		return def;
	return std::clamp(v, lo, hi);
}

bool parse_hex_byte(const char *p, uint8_t &out)
{
	auto hex_val = [](char c) -> int {
		if (c >= '0' && c <= '9')
			return c - '0';
		if (c >= 'a' && c <= 'f')
			return 10 + (c - 'a');
		if (c >= 'A' && c <= 'F')
			return 10 + (c - 'A');
		return -1;
	};
	int hi = hex_val(p[0]);
	int lo = hex_val(p[1]);
	if (hi < 0 || lo < 0)
		return false;
	out = static_cast<uint8_t>((hi << 4) | lo);
	return true;
}

bool is_ascii_space(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string trim_str(const std::string &s)
{
	size_t b = 0;
	while (b < s.size() && is_ascii_space(s[b]))
		++b;
	size_t e = s.size();
	while (e > b && is_ascii_space(s[e - 1]))
		--e;
	return s.substr(b, e - b);
}

// Parses trailing `{key=value ...}` annotation on a heading line, returning the offset where the
// preceding whitespace + `{...}` begins, or std::string::npos if none.
size_t find_annotation_start(const std::string &body, std::map<std::string, std::string> *out_attrs)
{
	size_t end = body.size();
	while (end > 0 && is_ascii_space(body[end - 1]))
		--end;
	if (end == 0 || body[end - 1] != '}')
		return std::string::npos;

	size_t open = body.rfind('{', end - 1);
	if (open == std::string::npos || open == 0)
		return std::string::npos;
	if (!is_ascii_space(body[open - 1]))
		return std::string::npos;

	size_t ws_start = open;
	while (ws_start > 0 && is_ascii_space(body[ws_start - 1]))
		--ws_start;
	if (ws_start > 0 && body[ws_start - 1] == '\\')
		return std::string::npos;

	std::string inner = trim_str(body.substr(open + 1, end - 1 - (open + 1)));
	if (inner.empty() || inner.find('{') != std::string::npos || inner.find('}') != std::string::npos)
		return std::string::npos;

	auto is_key_char = [](char c) {
		return (c >= 'a' && c <= 'z') || c == '_';
	};
	size_t i = 0;
	while (i < inner.size() && is_key_char(inner[i]))
		++i;
	if (i == 0)
		return std::string::npos;
	while (i < inner.size() && is_ascii_space(inner[i]))
		++i;
	if (i >= inner.size() || inner[i] != '=')
		return std::string::npos;

	std::map<std::string, std::string> attrs;
	size_t pos = 0;
	while (pos < inner.size()) {
		while (pos < inner.size() && is_ascii_space(inner[pos]))
			++pos;
		if (pos >= inner.size())
			break;
		size_t ks = pos;
		while (pos < inner.size() && is_key_char(inner[pos]))
			++pos;
		std::string key = inner.substr(ks, pos - ks);
		size_t eq = pos;
		while (eq < inner.size() && is_ascii_space(inner[eq]))
			++eq;
		if (key.empty() || eq >= inner.size() || inner[eq] != '=') {
			while (pos < inner.size() && !is_ascii_space(inner[pos]))
				++pos;
			continue;
		}
		pos = eq + 1;
		while (pos < inner.size() && is_ascii_space(inner[pos]))
			++pos;
		std::string val;
		if (pos < inner.size() && inner[pos] == '"') {
			++pos;
			size_t vs = pos;
			while (pos < inner.size() && inner[pos] != '"')
				++pos;
			val = inner.substr(vs, pos - vs);
			if (pos < inner.size() && inner[pos] == '"')
				++pos;
		} else {
			size_t vs = pos;
			while (pos < inner.size() && !is_ascii_space(inner[pos]) && inner[pos] != '"')
				++pos;
			val = inner.substr(vs, pos - vs);
		}
		attrs[key] = val;
	}
	if (attrs.empty())
		return std::string::npos;

	if (out_attrs)
		*out_attrs = std::move(attrs);
	return ws_start;
}

} // namespace

std::string rgba_to_hex(const RgbaColor &c)
{
	char buf[16];
	std::snprintf(buf, sizeof(buf), "#%02X%02X%02X%02X", static_cast<unsigned>(c.r), static_cast<unsigned>(c.g),
		      static_cast<unsigned>(c.b), static_cast<unsigned>(c.a));
	return buf;
}

bool hex_to_rgba(const std::string &hex, RgbaColor &out)
{
	if (hex.size() != 9 && hex.size() != 7)
		return false;
	if (hex[0] != '#')
		return false;
	RgbaColor tmp;
	if (!parse_hex_byte(&hex[1], tmp.r) || !parse_hex_byte(&hex[3], tmp.g) || !parse_hex_byte(&hex[5], tmp.b))
		return false;
	if (hex.size() == 9) {
		if (!parse_hex_byte(&hex[7], tmp.a))
			return false;
	} else {
		tmp.a = 255;
	}
	out = tmp;
	return true;
}

std::string generate_layer_id(const char *prefix)
{
	static std::atomic<uint64_t> seq{1};
	static thread_local std::mt19937_64 rng{std::random_device{}()};
	const uint64_t n = seq.fetch_add(1, std::memory_order_relaxed);
	const uint32_t rnd = static_cast<uint32_t>(rng() & 0xFFFFu);
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%s-%llx-%04x", prefix ? prefix : "layer", static_cast<unsigned long long>(n),
		      static_cast<unsigned>(rnd));
	return buf;
}

bool effective_visible(const Composition &comp, const Layer &layer)
{
	if (!layer.visible)
		return false;
	if (!layer.group_id.empty()) {
		for (const auto &g : comp.groups) {
			if (g.id == layer.group_id)
				return g.visible;
		}
	}
	return true;
}

bool effective_locked(const Composition &comp, const Layer &layer)
{
	if (layer.locked)
		return true;
	if (!layer.group_id.empty()) {
		for (const auto &g : comp.groups) {
			if (g.id == layer.group_id)
				return g.locked;
		}
	}
	return false;
}

Layer make_title_layer(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Título";
	l.markdown = "# Bienvenidos al directo {fx=wavy+rainbow+glow amplitude=10 speed=0.4 glow=0.35}";
	l.rect = {std::round(160.0 * sx), std::round(120.0 * sy), std::round(1600.0 * sx), std::round(220.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(54.0 * sy)), 16, 256);
	l.style.font_weight = 800;
	l.style.italic = false;
	l.style.foreground = {255, 255, 255, 255};
	l.style.line_height = 1.2;
	l.style.align = "center";
	return l;
}

Layer make_subtitle_layer(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Subtítulo";
	l.markdown = "## Un subtítulo para tu escena";
	l.rect = {std::round(260.0 * sx), std::round(340.0 * sy), std::round(1400.0 * sx), std::round(120.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(34.0 * sy)), 14, 256);
	l.style.font_weight = 700;
	l.style.italic = false;
	l.style.foreground = {255, 255, 255, 255};
	l.style.line_height = 1.2;
	l.style.align = "center";
	return l;
}

Layer make_text_layer(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Texto";
	l.markdown = "Texto en **Markdown** nativo con *énfasis* y `código`.";
	l.rect = {std::round(240.0 * sx), std::round(420.0 * sy), std::round(900.0 * sx), std::round(180.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(36.0 * sy)), 14, 256);
	l.style.font_weight = 400;
	l.style.italic = false;
	l.style.foreground = {240, 240, 240, 255};
	l.style.line_height = 1.3;
	l.style.align = "left";
	return l;
}

Layer make_table_layer(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Tabla";
	l.markdown = "## Estado {fx=aurora+pulse speed=0.25}\n\n"
		     "| Servicio | Estado |\n"
		     "|---|---|\n"
		     "| Stream | **EN LÍNEA** |\n"
		     "| Audio | **OK** |\n"
		     "| Chat | ~~esperando~~ activo |";
	l.rect = {std::round(1220.0 * sx), std::round(360.0 * sy), std::round(560.0 * sx), std::round(420.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(30.0 * sy)), 14, 256);
	l.style.font_weight = 400;
	l.style.italic = false;
	l.style.foreground = {255, 255, 255, 255};
	l.style.line_height = 1.25;
	l.style.align = "left";
	return l;
}

Composition default_composition(uint32_t width, uint32_t height)
{
	Composition comp;
	comp.schema_version = kSchemaVersion;
	comp.canvas_width = std::clamp(width, 64u, kMaxCanvasSize);
	comp.canvas_height = std::clamp(height, 64u, kMaxCanvasSize);
	comp.background = {0, 0, 0, 0};
	comp.layers.push_back(make_title_placeholder(comp.canvas_width, comp.canvas_height));
	comp.layers.push_back(make_body_placeholder(comp.canvas_width, comp.canvas_height));
	return comp;
}

Layer make_title_placeholder(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Título";
	l.placeholder = "title";
	l.rect = {std::round(160.0 * sx), std::round(90.0 * sy), std::round(1600.0 * sx), std::round(200.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(88.0 * sy)), 16, 256);
	l.style.font_weight = 700;
	l.style.italic = false;
	l.style.foreground = {255, 255, 255, 255};
	l.style.line_height = 1.15;
	l.style.align = "center";
	return l;
}

Layer make_body_placeholder(uint32_t canvas_w, uint32_t canvas_h)
{
	const double sx = static_cast<double>(canvas_w) / 1920.0;
	const double sy = static_cast<double>(canvas_h) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = "Texto";
	l.placeholder = "body";
	l.rect = {std::round(160.0 * sx), std::round(330.0 * sy), std::round(1600.0 * sx), std::round(660.0 * sy)};
	l.style.font_family = "Segoe UI";
	l.style.font_size = std::clamp(static_cast<int>(std::lround(44.0 * sy)), 14, 256);
	l.style.font_weight = 400;
	l.style.italic = false;
	l.style.foreground = {240, 240, 240, 255};
	l.style.line_height = 1.3;
	l.style.align = "left";
	return l;
}

namespace {
bool parse_composition_json_impl(const std::string &json_str, Composition &out, std::string *error);
}

bool parse_composition_json(const std::string &json_str, Composition &out, std::string *error)
{
	// value() and get<>() throw type_error on unexpected types; this is called from Qt slots
	// and from OBS callbacks, where an escaping exception ends in std::terminate.
	try {
		return parse_composition_json_impl(json_str, out, error);
	} catch (const std::exception &e) {
		if (error)
			*error = std::string("Composición inválida: ") + e.what();
		return false;
	} catch (...) {
		if (error)
			*error = "Composición inválida.";
		return false;
	}
}

namespace {
// {"type": "rise", "duration": 0.6, "delay": 0}; missing, unknown or invalid = no animation
LayerAnim parse_anim(const json &lj, const char *key)
{
	LayerAnim a;
	if (!lj.contains(key) || !lj[key].is_object())
		return a;
	const auto &aj = lj[key];
	if (aj.contains("type") && aj["type"].is_string())
		a.kind = anim_kind_from_name(aj["type"].get<std::string>());
	if (aj.contains("duration") && aj["duration"].is_number())
		a.duration = clamp_d(aj["duration"].get<double>(), kMinAnimDuration, kMaxAnimDuration, 0.6);
	if (aj.contains("delay") && aj["delay"].is_number())
		a.delay = clamp_d(aj["delay"].get<double>(), 0.0, kMaxAnimDelay, 0.0);
	if (aj.contains("by") && aj["by"].is_string())
		a.unit = anim_unit_from_name(aj["by"].get<std::string>());
	return a;
}

bool parse_composition_json_impl(const std::string &json_str, Composition &out, std::string *error)
{
	if (json_str.empty()) {
		if (error)
			*error = "Composición vacía.";
		return false;
	}

	json j;
	try {
		j = json::parse(json_str);
	} catch (const std::exception &e) {
		if (error)
			*error = std::string("JSON inválido: ") + e.what();
		return false;
	}

	if (!j.is_object()) {
		if (error)
			*error = "La composición debe ser un objeto JSON.";
		return false;
	}

	const int ver = j.value("schemaVersion", 0);
	if (ver != kSchemaVersion) {
		if (error)
			*error = "Versión de esquema no soportada: " + std::to_string(ver);
		return false;
	}

	Composition comp;
	comp.schema_version = kSchemaVersion;

	if (j.contains("canvas") && j["canvas"].is_object()) {
		const auto &cv = j["canvas"];
		comp.canvas_width = static_cast<uint32_t>(
			clamp_d(cv.value("width", 1920.0), 64.0, static_cast<double>(kMaxCanvasSize), 1920.0));
		comp.canvas_height = static_cast<uint32_t>(
			clamp_d(cv.value("height", 1080.0), 64.0, static_cast<double>(kMaxCanvasSize), 1080.0));
		if (cv.contains("background") && cv["background"].is_string()) {
			RgbaColor bg;
			if (hex_to_rgba(cv["background"].get<std::string>(), bg))
				comp.background = bg;
		}
	}

	std::unordered_set<std::string> seen_ids;
	if (j.contains("groups") && j["groups"].is_array()) {
		for (const auto &g : j["groups"]) {
			if (!g.is_object() || !g.contains("id") || !g["id"].is_string())
				continue;
			std::string gid = g["id"].get<std::string>();
			if (gid.empty() || !seen_ids.insert(gid).second)
				continue;
			LayerGroup lg;
			lg.id = std::move(gid);
			lg.name = g.value("name", std::string("Grupo"));
			lg.visible = g.value("visible", true);
			lg.locked = g.value("locked", false);
			comp.groups.push_back(std::move(lg));
		}
	}

	size_t total_bytes = 0;
	if (j.contains("layers") && j["layers"].is_array()) {
		for (const auto &lj : j["layers"]) {
			if (!lj.is_object())
				continue;
			if (lj.value("kind", std::string()) != "markdown")
				continue;
			if (comp.layers.size() >= kMaxLayers)
				break;

			Layer l;
			l.id = lj.value("id", std::string());
			if (l.id.empty() || !seen_ids.insert(l.id).second)
				l.id = generate_layer_id("layer");

			l.name = lj.value("name", std::string("Capa"));

			if (lj.contains("content") && lj["content"].is_object()) {
				const auto &ct = lj["content"];
				if (ct.contains("markdown") && ct["markdown"].is_string())
					l.markdown = ct["markdown"].get<std::string>();
			}
			total_bytes += l.markdown.size();

			if (lj.contains("rect") && lj["rect"].is_object()) {
				const auto &rc = lj["rect"];
				const double lim = static_cast<double>(kMaxCanvasSize);
				l.rect.x = clamp_d(rc.value("x", 0.0), -lim, lim, 0.0);
				l.rect.y = clamp_d(rc.value("y", 0.0), -lim, lim, 0.0);
				l.rect.width = clamp_d(rc.value("width", 400.0), 16.0, lim, 400.0);
				l.rect.height = clamp_d(rc.value("height", 120.0), 16.0, lim, 120.0);
			}

			if (lj.contains("style") && lj["style"].is_object()) {
				const auto &st = lj["style"];
				if (st.contains("font") && st["font"].is_object()) {
					const auto &fn = st["font"];
					l.style.font_family = fn.value("family", std::string("Segoe UI"));
					l.style.font_size = std::clamp(fn.value("size", 48), 8, 512);
					l.style.font_weight = std::clamp(fn.value("weight", 700), 100, 900);
					l.style.italic = fn.value("italic", false);
				}
				if (st.contains("foreground") && st["foreground"].is_string()) {
					RgbaColor fg;
					if (hex_to_rgba(st["foreground"].get<std::string>(), fg))
						l.style.foreground = fg;
				}
				l.style.line_height = clamp_d(st.value("lineHeight", 1.2), 0.8, 3.0, 1.2);
				std::string al = st.value("align", std::string("left"));
				if (al == "left" || al == "center" || al == "right" || al == "justify")
					l.style.align = std::move(al);
			}

			l.opacity = clamp_d(lj.value("opacity", 1.0), 0.0, 1.0, 1.0);
			l.visible = lj.value("visible", true);
			l.locked = lj.value("locked", false);

			if (lj.contains("placeholder") && lj["placeholder"].is_string()) {
				const std::string ph = lj["placeholder"].get<std::string>();
				if (ph == "title" || ph == "body")
					l.placeholder = ph;
			}

			l.anim_in = parse_anim(lj, "animIn");
			l.anim_out = parse_anim(lj, "animOut");

			if (lj.contains("groupId") && lj["groupId"].is_string()) {
				const std::string gid = lj["groupId"].get<std::string>();
				for (const auto &g : comp.groups) {
					if (g.id == gid) {
						l.group_id = gid;
						break;
					}
				}
			}

			comp.layers.push_back(std::move(l));
		}
	}

	if (total_bytes > kMaxSourceBytes) {
		if (error)
			*error = "El texto excede el límite de 256 KB.";
		return false;
	}

	out = std::move(comp);
	return true;
}
} // namespace

std::string serialize_composition_json(const Composition &comp)
{
	json j;
	j["schemaVersion"] = kSchemaVersion;
	j["canvas"] = {
		{"width", comp.canvas_width},
		{"height", comp.canvas_height},
		{"background", rgba_to_hex(comp.background)},
	};

	json jgroups = json::array();
	for (const auto &g : comp.groups) {
		jgroups.push_back({
			{"id", g.id},
			{"name", g.name},
			{"visible", g.visible},
			{"locked", g.locked},
		});
	}
	j["groups"] = std::move(jgroups);

	json jlayers = json::array();
	for (const auto &l : comp.layers) {
		json lj = {
			{"id", l.id},
			{"kind", "markdown"},
			{"name", l.name},
			{"content", {{"mode", "embedded"}, {"markdown", l.markdown}}},
			{"rect",
			 {{"x", l.rect.x}, {"y", l.rect.y}, {"width", l.rect.width}, {"height", l.rect.height}}},
			{"style",
			 {
				 {"font",
				  {
					  {"family", l.style.font_family},
					  {"size", l.style.font_size},
					  {"weight", l.style.font_weight},
					  {"italic", l.style.italic},
				  }},
				 {"foreground", rgba_to_hex(l.style.foreground)},
				 {"lineHeight", l.style.line_height},
				 {"align", l.style.align},
			 }},
			{"opacity", l.opacity},
			{"visible", l.visible},
			{"locked", l.locked},
		};
		if (l.group_id.empty())
			lj["groupId"] = nullptr;
		else
			lj["groupId"] = l.group_id;
		if (!l.placeholder.empty())
			lj["placeholder"] = l.placeholder;
		auto put_anim = [&lj](const char *key, const LayerAnim &a) {
			if (!a.active())
				return;
			lj[key] = {{"type", anim_kind_name(a.kind)}, {"duration", a.duration}, {"delay", a.delay}};
			if (a.unit != AnimUnit::Layer)
				lj[key]["by"] = anim_unit_name(a.unit);
		};
		put_anim("animIn", l.anim_in);
		put_anim("animOut", l.anim_out);
		jlayers.push_back(std::move(lj));
	}
	j["layers"] = std::move(jlayers);

	// replace: invalid UTF-8 in a name or text must not throw (an exception here would abort OBS)
	return j.dump(-1, ' ', false, json::error_handler_t::replace);
}

bool find_first_heading_fx(const std::string &markdown, int &out_line, FxConfig &out_fx)
{
	bool in_fence = false;
	char fence_char = '\0';
	size_t fence_len = 0;

	int line_num = 0;
	size_t pos = 0;
	while (pos <= markdown.size()) {
		size_t nl = markdown.find('\n', pos);
		bool has_nl = (nl != std::string::npos);
		std::string line = has_nl ? markdown.substr(pos, nl - pos) : markdown.substr(pos);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();

		size_t lead = 0;
		while (lead < line.size() && lead < 3 && line[lead] == ' ')
			++lead;

		if (lead < line.size() && (line[lead] == '`' || line[lead] == '~')) {
			char fc = line[lead];
			size_t k = lead;
			while (k < line.size() && line[k] == fc)
				++k;
			size_t run = k - lead;
			if (run >= 3) {
				if (!in_fence) {
					in_fence = true;
					fence_char = fc;
					fence_len = run;
				} else if (fc == fence_char && run >= fence_len && trim_str(line.substr(k)).empty()) {
					in_fence = false;
				}
			}
		}

		if (!in_fence && lead < line.size() && line[lead] == '#') {
			size_t h = lead;
			while (h < line.size() && line[h] == '#' && (h - lead) < 6)
				++h;
			if (h < line.size() && (line[h] == ' ' || line[h] == '\t')) {
				size_t content_start = h;
				while (content_start < line.size() &&
				       (line[content_start] == ' ' || line[content_start] == '\t'))
					++content_start;
				std::string body = line.substr(content_start);
				std::map<std::string, std::string> attrs;
				out_line = line_num;
				if (find_annotation_start(body, &attrs) != std::string::npos) {
					out_fx = validate_fx_attrs(attrs).config;
				} else {
					out_fx = FxConfig{};
				}
				return true;
			}
		}

		if (!has_nl)
			break;
		pos = nl + 1;
		++line_num;
	}

	out_line = -1;
	out_fx = FxConfig{};
	return false;
}

std::string patch_heading_fx(const std::string &markdown, int line_index, const FxConfig &fx)
{
	if (line_index < 0)
		return markdown;

	std::vector<std::string> lines;
	size_t pos = 0;
	while (pos <= markdown.size()) {
		size_t nl = markdown.find('\n', pos);
		if (nl == std::string::npos) {
			lines.push_back(markdown.substr(pos));
			break;
		}
		lines.push_back(markdown.substr(pos, nl - pos));
		pos = nl + 1;
	}

	if (static_cast<size_t>(line_index) >= lines.size())
		return markdown;

	std::string &line = lines[static_cast<size_t>(line_index)];
	const bool had_cr = !line.empty() && line.back() == '\r';
	std::string body = had_cr ? line.substr(0, line.size() - 1) : line;

	size_t lead = 0;
	while (lead < body.size() && lead < 3 && body[lead] == ' ')
		++lead;
	size_t h = lead;
	while (h < body.size() && body[h] == '#' && (h - lead) < 6)
		++h;
	if (h == lead || h >= body.size() || (body[h] != ' ' && body[h] != '\t'))
		return markdown;

	size_t content_start = h;
	while (content_start < body.size() && (body[content_start] == ' ' || body[content_start] == '\t'))
		++content_start;

	std::string text = body.substr(content_start);
	const size_t ann_pos = find_annotation_start(text, nullptr);
	std::string clean = (ann_pos != std::string::npos) ? text.substr(0, ann_pos) : text;
	while (!clean.empty() && is_ascii_space(clean.back()))
		clean.pop_back();

	const std::string annot = format_fx_annotation(fx);
	std::string next = body.substr(0, content_start) + clean;
	if (!annot.empty())
		next += " " + annot;
	if (had_cr)
		next.push_back('\r');
	line = std::move(next);

	std::string out;
	out.reserve(markdown.size() + 32);
	for (size_t i = 0; i < lines.size(); ++i) {
		if (i > 0)
			out.push_back('\n');
		out += lines[i];
	}
	return out;
}

} // namespace mdfx
