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

#include "fx-config.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace mdfx {
namespace {

struct ParamSpec {
	const char *name;
	float min_val;
	float max_val;
	float def_val;
	float FxConfig::*field;
};

constexpr ParamSpec kParams[] = {
	{"speed", 0.0f, 10.0f, 0.33f, &FxConfig::speed},
	{"glow", 0.0f, 1.0f, 0.25f, &FxConfig::glow},
	{"amplitude", 0.0f, 64.0f, 8.0f, &FxConfig::amplitude},
	{"frequency", 0.0f, 4.0f, 2.0f, &FxConfig::frequency},
	{"phase", 0.0f, 1.0f, 0.0f, &FxConfig::phase},
	{"glitch", 0.0f, 1.0f, 0.5f, &FxConfig::glitch},
	{"stroke", 0.5f, 12.0f, 2.0f, &FxConfig::stroke},
	{"echo", 0.0f, 64.0f, 10.0f, &FxConfig::echo},
	{"shadow", 0.0f, 1.0f, 0.5f, &FxConfig::shadow},
	{"blur", 0.0f, 40.0f, 10.0f, &FxConfig::blur},
	{"refraction", -100.0f, 100.0f, 40.0f, &FxConfig::refraction},
	{"flare", 0.0f, 1.0f, 0.6f, &FxConfig::flare},
	{"trail", 0.05f, 1.0f, 0.3f, &FxConfig::trail},
	{"angle", 0.0f, 360.0f, 0.0f, &FxConfig::angle},
	{"flow", -2.0f, 2.0f, 0.0f, &FxConfig::flow},
};
constexpr uint32_t kDefaultBg = 0x000000B3u;

struct EffectSpec {
	const char *name;
	int rank;
};

constexpr EffectSpec kEffects[] = {
	{"wavy", 0},   {"glitch", 0}, {"rainbow", 1}, {"aurora", 1}, {"crystal", 1},  {"gradient", 1},
	{"hollow", 2}, {"pulse", 3},  {"echo", 4},    {"glow", 5},   {"neon", 5},     {"flare", 6},
	{"trace", 7},  {"lift", 8},   {"pill", 9},    {"glass", 9},  {"squircle", 9},
};
constexpr int kRankCount = 10;

void enable_effect(FxConfig &cfg, const std::string &name)
{
	if (name == "wavy")
		cfg.has_wavy = true;
	else if (name == "glitch")
		cfg.has_glitch = true;
	else if (name == "rainbow")
		cfg.color_fx = ColorFx::Rainbow;
	else if (name == "aurora")
		cfg.color_fx = ColorFx::Aurora;
	else if (name == "crystal")
		cfg.color_fx = ColorFx::Crystal;
	else if (name == "gradient")
		cfg.color_fx = ColorFx::Gradient;
	else if (name == "hollow")
		cfg.has_hollow = true;
	else if (name == "pulse")
		cfg.has_pulse = true;
	else if (name == "echo")
		cfg.has_echo = true;
	else if (name == "glow")
		cfg.has_glow = true;
	else if (name == "neon")
		cfg.has_neon = true;
	else if (name == "flare")
		cfg.has_flare = true;
	else if (name == "trace")
		cfg.has_trace = true;
	else if (name == "lift")
		cfg.has_lift = true;
	else if (name == "pill")
		cfg.backdrop = BackdropFx::Pill;
	else if (name == "glass")
		cfg.backdrop = BackdropFx::Glass;
	else if (name == "squircle")
		cfg.backdrop = BackdropFx::Squircle;
}

// "#RGB", "#RRGGBB" or "#RRGGBBAA" -> 0xRRGGBBAA
bool parse_hex_color(const std::string &s, uint32_t &out)
{
	if (s.size() < 2 || s[0] != '#')
		return false;
	std::string hex = s.substr(1);
	for (char ch : hex)
		if (!std::isxdigit(static_cast<unsigned char>(ch)))
			return false;
	if (hex.size() == 3)
		hex = {hex[0], hex[0], hex[1], hex[1], hex[2], hex[2]};
	if (hex.size() == 6)
		hex += "FF";
	if (hex.size() != 8)
		return false;
	out = static_cast<uint32_t>(std::strtoul(hex.c_str(), nullptr, 16));
	return true;
}

std::string format_hex_color(uint32_t c)
{
	char buf[16];
	std::snprintf(buf, sizeof(buf), "#%08X", c);
	return buf;
}

// #RRGGBB when opaque, #RRGGBBAA otherwise
std::string format_color_short(uint32_t c)
{
	char buf[16];
	if ((c & 0xFFu) == 0xFFu)
		std::snprintf(buf, sizeof(buf), "#%06X", c >> 8);
	else
		std::snprintf(buf, sizeof(buf), "#%08X", c);
	return buf;
}
std::string trim(const std::string &s)
{
	size_t b = 0;
	while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n'))
		++b;
	size_t e = s.size();
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n'))
		--e;
	return s.substr(b, e - b);
}

bool parse_finite_float(const std::string &s, float &out)
{
	if (s.empty())
		return false;
	char *end = nullptr;
	const double v = std::strtod(s.c_str(), &end);
	if (!end || end == s.c_str() || *end != '\0' || !std::isfinite(v))
		return false;
	out = static_cast<float>(v);
	return true;
}

std::string format_number(float v)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.3f", static_cast<double>(v));
	std::string s(buf);
	while (!s.empty() && s.back() == '0')
		s.pop_back();
	if (!s.empty() && s.back() == '.')
		s.pop_back();
	return s.empty() ? "0" : s;
}

} // namespace

FxValidationResult validate_fx_attrs(const std::map<std::string, std::string> &attrs)
{
	FxValidationResult res;

	auto fx_it = attrs.find("fx");
	if (fx_it != attrs.end()) {
		const std::string &fx_str = fx_it->second;
		bool has_group[kRankCount] = {};
		int last_rank = -1;
		int count = 0;

		size_t pos = 0;
		while (pos <= fx_str.size()) {
			size_t plus = fx_str.find('+', pos);
			std::string name =
				trim(plus == std::string::npos ? fx_str.substr(pos) : fx_str.substr(pos, plus - pos));
			if (!name.empty()) {
				int rank = -1;
				for (const auto &e : kEffects)
					if (name == e.name)
						rank = e.rank;

				if (rank < 0) {
					res.diags.push_back({"warn", "Efecto desconocido: " + name});
				} else if (has_group[rank]) {
					res.diags.push_back({"warn", name + ": efecto duplicado en el mismo grupo"});
				} else if (rank < last_rank) {
					res.diags.push_back(
						{"warn", name + ": orden no soportado (va antes en la cadena)"});
				} else if (count >= kMaxFxEffects) {
					res.diags.push_back(
						{"warn", "Máximo " + std::to_string(kMaxFxEffects) + " efectos"});
					break;
				} else {
					has_group[rank] = true;
					last_rank = rank;
					++count;
					enable_effect(res.config, name);
				}
			}
			if (plus == std::string::npos)
				break;
			pos = plus + 1;
		}
	}

	for (const auto &spec : kParams) {
		float &target = res.config.*(spec.field);
		auto it = attrs.find(spec.name);
		if (it == attrs.end()) {
			target = spec.def_val;
			continue;
		}
		float v = 0.0f;
		if (!parse_finite_float(it->second, v) || v < spec.min_val || v > spec.max_val) {
			res.diags.push_back({"warn", std::string(spec.name) + "=" + it->second + " fuera de rango"});
			target = spec.def_val;
		} else {
			target = v;
		}
	}

	if (auto it = attrs.find("bg"); it != attrs.end()) {
		if (!parse_hex_color(it->second, res.config.bg)) {
			res.diags.push_back({"warn", "bg=" + it->second + " no es un color #RRGGBB[AA]"});
			res.config.bg = kDefaultBg;
		}
	}

	// colors=#A,#B[,#C[,#D]]: the stops of the gradient
	if (auto it = attrs.find("colors"); it != attrs.end()) {
		std::array<uint32_t, 4> cols{};
		int n = 0;
		bool ok = true;
		size_t pos = 0;
		while (ok && pos <= it->second.size()) {
			const size_t comma = it->second.find(',', pos);
			const std::string item = trim(comma == std::string::npos ? it->second.substr(pos)
										 : it->second.substr(pos, comma - pos));
			if (n >= 4 || !parse_hex_color(item, cols[n]))
				ok = false;
			else
				++n;
			if (comma == std::string::npos)
				break;
			pos = comma + 1;
		}
		if (!ok || n < 2) {
			res.diags.push_back(
				{"warn", "colors=" + it->second + " debe ser de 2 a 4 colores #RRGGBB[AA]"});
		} else {
			for (int i = n; i < 4; ++i)
				cols[i] = cols[n - 1];
			res.config.colors = cols;
			res.config.color_count = n;
		}
	}

	for (const auto &[k, _] : attrs) {
		if (k == "fx" || k == "bg" || k == "colors")
			continue;
		bool known = false;
		for (const auto &spec : kParams)
			known = known || k == spec.name;
		if (!known)
			res.diags.push_back({"warn", "Parámetro desconocido: " + k});
	}

	return res;
}

std::vector<std::string> fx_chain_names(const FxConfig &cfg)
{
	std::vector<std::string> chain;
	if (cfg.has_wavy)
		chain.emplace_back("wavy");
	else if (cfg.has_glitch)
		chain.emplace_back("glitch");
	if (cfg.color_fx == ColorFx::Rainbow)
		chain.emplace_back("rainbow");
	else if (cfg.color_fx == ColorFx::Aurora)
		chain.emplace_back("aurora");
	else if (cfg.color_fx == ColorFx::Crystal)
		chain.emplace_back("crystal");
	else if (cfg.color_fx == ColorFx::Gradient)
		chain.emplace_back("gradient");
	if (cfg.has_hollow)
		chain.emplace_back("hollow");
	if (cfg.has_pulse)
		chain.emplace_back("pulse");
	if (cfg.has_echo)
		chain.emplace_back("echo");
	if (cfg.has_glow)
		chain.emplace_back("glow");
	else if (cfg.has_neon)
		chain.emplace_back("neon");
	if (cfg.has_flare)
		chain.emplace_back("flare");
	if (cfg.has_trace)
		chain.emplace_back("trace");
	if (cfg.has_lift)
		chain.emplace_back("lift");
	if (cfg.backdrop == BackdropFx::Pill)
		chain.emplace_back("pill");
	else if (cfg.backdrop == BackdropFx::Glass)
		chain.emplace_back("glass");
	else if (cfg.backdrop == BackdropFx::Squircle)
		chain.emplace_back("squircle");
	return chain;
}
std::string format_fx_annotation(const FxConfig &cfg)
{
	if (!cfg.active())
		return {};

	const auto chain = fx_chain_names(cfg);
	std::ostringstream oss;
	oss << "{fx=";
	for (size_t i = 0; i < chain.size(); ++i) {
		if (i > 0)
			oss << '+';
		oss << chain[i];
	}

	auto put = [&](bool used, const char *name, float v, float def) {
		if (used && std::fabs(v - def) > 1e-4f)
			oss << ' ' << name << '=' << format_number(v);
	};
	put(cfg.animated(), "speed", cfg.speed, 0.33f);
	put(cfg.has_glow || cfg.has_neon, "glow", cfg.glow, 0.25f);
	put(cfg.has_wavy, "amplitude", cfg.amplitude, 8.0f);
	put(cfg.has_wavy, "frequency", cfg.frequency, 2.0f);
	put(cfg.has_wavy, "phase", cfg.phase, 0.0f);
	put(cfg.has_glitch, "glitch", cfg.glitch, 0.5f);
	put(cfg.has_hollow, "stroke", cfg.stroke, 2.0f);
	put(cfg.has_echo, "echo", cfg.echo, 10.0f);
	put(cfg.has_lift, "shadow", cfg.shadow, 0.5f);
	put(cfg.needs_scene(), "blur", cfg.blur, 10.0f);
	put(cfg.needs_scene(), "refraction", cfg.refraction, 40.0f);
	put(cfg.has_flare, "flare", cfg.flare, 0.6f);
	put(cfg.has_trace, "trail", cfg.trail, 0.3f);
	if (cfg.color_fx == ColorFx::Gradient) {
		const FxConfig defaults;
		if (cfg.colors != defaults.colors || cfg.color_count != defaults.color_count) {
			oss << " colors=";
			for (int i = 0; i < cfg.color_count; ++i)
				oss << (i ? "," : "") << format_color_short(cfg.colors[i]);
		}
	}
	put(cfg.color_fx == ColorFx::Gradient, "angle", cfg.angle, 0.0f);
	put(cfg.color_fx == ColorFx::Gradient, "flow", cfg.flow, 0.0f);
	if (cfg.backdrop != BackdropFx::None && cfg.bg != kDefaultBg)
		oss << " bg=" << format_hex_color(cfg.bg);

	oss << '}';
	return oss.str();
}

int compute_fx_padding(const FxConfig &cfg, int heading_width, int heading_height)
{
	float pad = 4.0f;
	if (cfg.has_wavy)
		pad += std::ceil(cfg.amplitude) + 2.0f;
	if (cfg.has_glitch)
		pad += std::ceil(static_cast<float>(heading_height) * 0.12f * cfg.glitch) + 4.0f;
	if (cfg.has_hollow)
		pad += std::ceil(cfg.stroke) + 1.0f;
	if (cfg.has_pulse) {
		// 3% scale expansion around center -> 1.5% on each side
		pad += std::ceil(static_cast<float>(std::max(heading_width, heading_height)) * 0.02f) + 2.0f;
	}
	float extra = 0.0f; // effects that spread outward overlap, take the widest
	if (cfg.has_echo)
		extra = std::max(extra, cfg.echo * 3.0f + 2.0f);
	if ((cfg.has_glow || cfg.has_neon) && cfg.glow > 0.0f) {
		// Outer drop-shadow radius is (10 + 30*g) px -> 1.4x margin prevents any halo clipping
		const float neon_boost = cfg.has_neon ? 1.3f : 1.0f;
		extra = std::max(extra, std::ceil((10.0f + 30.0f * cfg.glow) * 1.4f * neon_boost));
	}
	if (cfg.has_lift)
		extra = std::max(extra, 8.0f + 0.12f * static_cast<float>(heading_height) + 30.0f);
	if (cfg.backdrop != BackdropFx::None)
		extra = std::max(extra, 0.6f * static_cast<float>(heading_height) + 6.0f);
	if (cfg.has_trace) // glow of the traced light: 3 sigma (see trace_glow_sigma) plus the ribbon
		extra = std::max(extra, 3.0f * trace_glow_sigma(heading_height) + 8.0f);
	if (cfg.has_flare) // the streak's soft band, a little above and below the letters
		extra = std::max(extra, 0.3f * static_cast<float>(heading_height) + 6.0f);
	pad += extra;
	return std::clamp(static_cast<int>(std::ceil(pad)), 8, 192);
}

int compute_fx_padding_x(const FxConfig &cfg, int heading_width, int heading_height)
{
	int pad = compute_fx_padding(cfg, heading_width, heading_height);
	if (cfg.has_flare && cfg.flare > 0.0f)
		pad = std::max(pad, static_cast<int>(std::ceil(1.5f * flare_length_px(heading_height))));
	return std::clamp(pad, 8, 640);
}

float flare_length_px(int heading_height)
{
	return std::clamp(2.5f * static_cast<float>(heading_height), 120.0f, 400.0f);
}

float trace_glow_sigma(int heading_height)
{
	// Same ratio for every size (big headings reach the cap): a fixed floor would fill the counters of small text
	return std::clamp(0.06f * static_cast<float>(heading_height), 2.0f, 20.0f);
}

float trace_line_width(int heading_height)
{
	return std::clamp(0.018f * static_cast<float>(heading_height), 1.25f, 6.0f);
}
} // namespace mdfx
