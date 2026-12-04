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

#include "templates.hpp"

#include <algorithm>
#include <cmath>

namespace mdfx {
namespace {

// Builds a layer laid out on a 1920x1080 reference and scaled to the real canvas.
struct LayerSpec {
	const char *name;
	const char *markdown;
	double x, y, w, h;
	const char *family;
	int size;
	int weight;
	bool italic;
	RgbaColor color;
	const char *align;
	double line_height = 1.2;
};

Layer make_layer(const LayerSpec &s, uint32_t cw, uint32_t ch, const std::string &group_id = {})
{
	const double sx = static_cast<double>(cw) / 1920.0;
	const double sy = static_cast<double>(ch) / 1080.0;
	Layer l;
	l.id = generate_layer_id("layer");
	l.name = s.name;
	l.markdown = s.markdown;
	l.rect = {std::round(s.x * sx), std::round(s.y * sy), std::round(s.w * sx), std::round(s.h * sy)};
	l.style.font_family = s.family;
	l.style.font_size = std::clamp(static_cast<int>(std::lround(s.size * sy)), 10, 256);
	l.style.font_weight = s.weight;
	l.style.italic = s.italic;
	l.style.foreground = s.color;
	l.style.line_height = s.line_height;
	l.style.align = s.align;
	l.group_id = group_id;
	return l;
}

TemplateResult single(const LayerSpec &s, uint32_t cw, uint32_t ch)
{
	TemplateResult r;
	r.layers.push_back(make_layer(s, cw, ch));
	return r;
}

TemplateResult grouped(const char *group_name, std::initializer_list<LayerSpec> specs, uint32_t cw, uint32_t ch)
{
	TemplateResult r;
	LayerGroup g;
	g.id = generate_layer_id("group");
	g.name = group_name;
	for (const auto &s : specs)
		r.layers.push_back(make_layer(s, cw, ch, g.id));
	r.group = std::move(g);
	return r;
}

constexpr RgbaColor kWhite = {255, 255, 255, 255};

} // namespace

const std::vector<TextTemplate> &text_templates()
{
	static const std::vector<TextTemplate> templates = {
		{
			"animated-title",
			"Template.AnimatedTitle",
			{"BIENVENIDOS",
			 "Bebas Neue",
			 400,
			 false,
			 "",
			 "",
			 ColorFx::Rainbow,
			 true,
			 true,
			 kWhite,
			 {34, 24, 64, 255},
			 "center"},
			{"Bebas Neue"},
			[](uint32_t cw, uint32_t ch) {
				return single(
					{"Título animado",
					 "# BIENVENIDOS AL DIRECTO {fx=wavy+rainbow+glow amplitude=10 speed=0.4 glow=0.35}",
					 160, 380, 1600, 260, "Bebas Neue", 96, 400, false, kWhite, "center"},
					cw, ch);
			},
		},
		{
			"lower-third",
			"Template.LowerThird",
			{"Tu Nombre",
			 "Montserrat",
			 800,
			 false,
			 "Streamer · Tema de hoy",
			 "Montserrat",
			 ColorFx::Aurora,
			 false,
			 false,
			 kWhite,
			 {18, 38, 48, 255},
			 "left"},
			{"Montserrat"},
			[](uint32_t cw, uint32_t ch) {
				return grouped("Tercio inferior",
					       {
						       {"Nombre", "# Tu Nombre {fx=aurora speed=0.25}", 120, 800, 1100,
							110, "Montserrat", 44, 800, false, kWhite, "left"},
						       {"Subtítulo",
							"Streamer · Tema de hoy",
							124,
							900,
							1100,
							70,
							"Montserrat",
							30,
							400,
							false,
							{225, 230, 240, 255},
							"left"},
					       },
					       cw, ch);
			},
		},
		{
			"neon",
			"Template.Neon",
			{"NEON",
			 "Monoton",
			 400,
			 false,
			 "",
			 "",
			 ColorFx::None,
			 false,
			 true,
			 {255, 90, 216, 255},
			 {20, 12, 30, 255},
			 "center"},
			{"Monoton"},
			[](uint32_t cw, uint32_t ch) {
				return single({"Neón",
					       "# NEON NIGHTS {fx=pulse+glow speed=0.5 glow=0.6}",
					       260,
					       400,
					       1400,
					       240,
					       "Monoton",
					       80,
					       400,
					       false,
					       {255, 90, 216, 255},
					       "center"},
					      cw, ch);
			},
		},
		{
			"handwritten",
			"Template.Handwritten",
			{"Gracias",
			 "Pacifico",
			 400,
			 false,
			 "por acompañarme hoy",
			 "Poppins",
			 ColorFx::None,
			 true,
			 false,
			 {255, 214, 120, 255},
			 {48, 30, 24, 255},
			 "center"},
			{"Pacifico", "Poppins"},
			[](uint32_t cw, uint32_t ch) {
				return grouped("Agradecimiento",
					       {
						       {"Gracias",
							"# ¡Gracias! {fx=wavy amplitude=6 speed=0.3}",
							360,
							360,
							1200,
							200,
							"Pacifico",
							72,
							400,
							false,
							{255, 214, 120, 255},
							"center"},
						       {"Mensaje", "por acompañarme hoy", 360, 560, 1200, 80, "Poppins",
							32, 400, false, kWhite, "center"},
					       },
					       cw, ch);
			},
		},
		{
			"starting-soon",
			"Template.StartingSoon",
			{"EMPEZAMOS",
			 "Anton",
			 400,
			 false,
			 "en unos minutos",
			 "Inter",
			 ColorFx::None,
			 false,
			 false,
			 kWhite,
			 {12, 40, 70, 255},
			 "center"},
			{"Anton", "Inter"},
			[](uint32_t cw, uint32_t ch) {
				return grouped("Empezamos",
					       {
						       {"Empezamos", "# EMPEZAMOS EN BREVE {fx=pulse speed=0.6}", 200,
							360, 1520, 220, "Anton", 92, 400, false, kWhite, "center"},
						       {"Detalle",
							"en unos minutos · ve por un café",
							200,
							590,
							1520,
							80,
							"Inter",
							32,
							400,
							false,
							{200, 215, 235, 255},
							"center"},
					       },
					       cw, ch);
			},
		},
		{
			"quote",
			"Template.Quote",
			{"“Una cita”",
			 "Playfair Display",
			 700,
			 true,
			 "— Autor",
			 "Playfair Display",
			 ColorFx::None,
			 false,
			 false,
			 kWhite,
			 {44, 36, 30, 255},
			 "left"},
			{"Playfair Display"},
			[](uint32_t cw, uint32_t ch) {
				return single(
					{"Cita",
					 "> *“La creatividad es la inteligencia divirtiéndose.”*\n>\n> — Albert Einstein",
					 260, 380, 1400, 280, "Playfair Display", 44, 400, false, kWhite, "left", 1.35},
					cw, ch);
			},
		},
		{
			"status-table",
			"Template.StatusTable",
			{"Estado",
			 "Inter",
			 800,
			 false,
			 "Stream · Audio · Chat",
			 "Inter",
			 ColorFx::Aurora,
			 false,
			 false,
			 kWhite,
			 {18, 30, 40, 255},
			 "left"},
			{"Inter"},
			[](uint32_t cw, uint32_t ch) {
				return single({"Tabla de estado",
					       "## Estado {fx=aurora+pulse speed=0.25}\n\n"
					       "| Servicio | Estado |\n|---|---|\n| Stream | **EN LÍNEA** |\n"
					       "| Audio | **OK** |\n| Chat | activo |",
					       1220, 360, 560, 420, "Inter", 30, 400, false, kWhite, "left", 1.25},
					      cw, ch);
			},
		},
		{
			"checklist",
			"Template.Checklist",
			{"Hoy",
			 "Poppins",
			 700,
			 false,
			 "☑ Intro  ☐ Juego  ☐ Q&A",
			 "Poppins",
			 ColorFx::None,
			 false,
			 true,
			 kWhite,
			 {30, 32, 44, 255},
			 "left"},
			{"Poppins"},
			[](uint32_t cw, uint32_t ch) {
				return single(
					{"Lista",
					 "## Hoy en el stream {fx=glow glow=0.3}\n\n- [x] Intro\n- [ ] Partida\n- [ ] Preguntas",
					 120, 140, 700, 400, "Poppins", 34, 400, false, kWhite, "left", 1.3},
					cw, ch);
			},
		},
	};
	return templates;
}

} // namespace mdfx
