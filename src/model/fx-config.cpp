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
};

constexpr ParamSpec kParams[] = {
	{"speed", 0.0f, 10.0f, 0.33f},
	{"glow", 0.0f, 1.0f, 0.25f},
	{"amplitude", 0.0f, 64.0f, 8.0f},
	{"frequency", 0.0f, 4.0f, 2.0f},
	{"phase", 0.0f, 1.0f, 0.0f},
};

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
		bool has_group[4] = {false, false, false, false};
		int last_rank = -1;
		int count = 0;

		size_t pos = 0;
		while (pos <= fx_str.size()) {
			size_t plus = fx_str.find('+', pos);
			std::string name =
				trim(plus == std::string::npos ? fx_str.substr(pos) : fx_str.substr(pos, plus - pos));
			if (!name.empty()) {
				int rank = -1;
				if (name == "wavy")
					rank = 0;
				else if (name == "rainbow" || name == "aurora")
					rank = 1;
				else if (name == "pulse")
					rank = 2;
				else if (name == "glow")
					rank = 3;

				if (rank < 0) {
					res.diags.push_back({"warn", "Efecto desconocido: " + name});
				} else if (has_group[rank]) {
					res.diags.push_back({"warn", name + ": efecto duplicado en el mismo grupo"});
				} else if (rank < last_rank) {
					res.diags.push_back({"warn", name + ": orden no soportado (va antes en la cadena)"});
				} else if (count >= 4) {
					res.diags.push_back({"warn", "Máximo 4 efectos"});
					break;
				} else {
					has_group[rank] = true;
					last_rank = rank;
					++count;
					if (name == "wavy")
						res.config.has_wavy = true;
					else if (name == "rainbow")
						res.config.color_fx = ColorFx::Rainbow;
					else if (name == "aurora")
						res.config.color_fx = ColorFx::Aurora;
					else if (name == "pulse")
						res.config.has_pulse = true;
					else if (name == "glow")
						res.config.has_glow = true;
				}
			}
			if (plus == std::string::npos)
				break;
			pos = plus + 1;
		}
	}

	auto apply_param = [&](const ParamSpec &spec, float &target) {
		auto it = attrs.find(spec.name);
		if (it == attrs.end()) {
			target = spec.def_val;
			return;
		}
		float v = 0.0f;
		if (!parse_finite_float(it->second, v) || v < spec.min_val || v > spec.max_val) {
			res.diags.push_back({"warn", std::string(spec.name) + "=" + it->second + " fuera de rango"});
			target = spec.def_val;
		} else {
			target = v;
		}
	};

	apply_param(kParams[0], res.config.speed);
	apply_param(kParams[1], res.config.glow);
	apply_param(kParams[2], res.config.amplitude);
	apply_param(kParams[3], res.config.frequency);
	apply_param(kParams[4], res.config.phase);

	for (const auto &[k, _] : attrs) {
		if (k == "fx" || k == "speed" || k == "glow" || k == "amplitude" || k == "frequency" || k == "phase")
			continue;
		res.diags.push_back({"warn", "Parámetro desconocido: " + k});
	}

	return res;
}

std::string format_fx_annotation(const FxConfig &cfg)
{
	if (!cfg.active())
		return {};

	std::vector<std::string> chain;
	if (cfg.has_wavy)
		chain.emplace_back("wavy");
	if (cfg.color_fx == ColorFx::Rainbow)
		chain.emplace_back("rainbow");
	else if (cfg.color_fx == ColorFx::Aurora)
		chain.emplace_back("aurora");
	if (cfg.has_pulse)
		chain.emplace_back("pulse");
	if (cfg.has_glow)
		chain.emplace_back("glow");

	std::ostringstream oss;
	oss << "{fx=";
	for (size_t i = 0; i < chain.size(); ++i) {
		if (i > 0)
			oss << '+';
		oss << chain[i];
	}

	const bool uses_speed = cfg.has_wavy || cfg.color_fx != ColorFx::None || cfg.has_pulse;
	if (uses_speed && std::fabs(cfg.speed - 0.33f) > 1e-4f)
		oss << " speed=" << format_number(cfg.speed);
	if (cfg.has_glow && std::fabs(cfg.glow - 0.25f) > 1e-4f)
		oss << " glow=" << format_number(cfg.glow);
	if (cfg.has_wavy && std::fabs(cfg.amplitude - 8.0f) > 1e-4f)
		oss << " amplitude=" << format_number(cfg.amplitude);
	if (cfg.has_wavy && std::fabs(cfg.frequency - 2.0f) > 1e-4f)
		oss << " frequency=" << format_number(cfg.frequency);
	if (cfg.has_wavy && std::fabs(cfg.phase - 0.0f) > 1e-4f)
		oss << " phase=" << format_number(cfg.phase);

	oss << '}';
	return oss.str();
}

int compute_fx_padding(const FxConfig &cfg, int heading_width, int heading_height)
{
	float pad = 4.0f;
	if (cfg.has_wavy)
		pad += std::ceil(cfg.amplitude) + 2.0f;
	if (cfg.has_pulse) {
		// 3% scale expansion around center -> 1.5% on each side
		pad += std::ceil(static_cast<float>(std::max(heading_width, heading_height)) * 0.02f) + 2.0f;
	}
	if (cfg.has_glow && cfg.glow > 0.0f) {
		// Outer drop-shadow radius is (10 + 30*g) px -> 1.5x margin prevents any halo clipping
		pad += std::ceil((10.0f + 30.0f * cfg.glow) * 1.4f);
	}
	return std::clamp(static_cast<int>(std::ceil(pad)), 8, 128);
}

} // namespace mdfx
