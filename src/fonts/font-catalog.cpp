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

#include "font-catalog.hpp"

#include <cctype>

namespace mdfx::fonts {

const std::vector<CatalogFont> &google_font_catalog()
{
	using C = FontCategory;
	// Same families as the HTML version (obs-markdown-fx/compose.js) plus a few Canva favourites.
	static const std::vector<CatalogFont> catalog = {
		// Display
		{"Bebas Neue", C::Display},
		{"Anton", C::Display},
		{"Oswald", C::Display},
		{"Archivo Black", C::Display},
		{"Abril Fatface", C::Display},
		{"Alfa Slab One", C::Display},
		{"Russo One", C::Display},
		{"Righteous", C::Display},
		{"Bangers", C::Display},
		{"Black Ops One", C::Display},
		{"Orbitron", C::Display},
		{"Audiowide", C::Display},
		{"Monoton", C::Display},
		{"Press Start 2P", C::Display},
		{"VT323", C::Display},
		{"Silkscreen", C::Display},
		// Sans
		{"Montserrat", C::Sans},
		{"Poppins", C::Sans},
		{"Inter", C::Sans},
		{"Roboto", C::Sans},
		{"Open Sans", C::Sans},
		{"Lato", C::Sans},
		{"Raleway", C::Sans},
		{"Nunito", C::Sans},
		{"Noto Sans", C::Sans},
		{"Source Sans 3", C::Sans},
		{"Ubuntu", C::Sans},
		{"Rubik", C::Sans},
		{"Work Sans", C::Sans},
		{"Fira Sans", C::Sans},
		{"DM Sans", C::Sans},
		{"Barlow", C::Sans},
		{"Kanit", C::Sans},
		{"Quicksand", C::Sans},
		{"Space Grotesk", C::Sans},
		{"Outfit", C::Sans},
		{"Lexend", C::Sans},
		{"Manrope", C::Sans},
		{"Archivo", C::Sans},
		{"Josefin Sans", C::Sans},
		{"Comfortaa", C::Sans},
		// Serif
		{"Playfair Display", C::Serif},
		{"Merriweather", C::Serif},
		{"Lora", C::Serif},
		{"PT Serif", C::Serif},
		{"Roboto Slab", C::Serif},
		{"Bitter", C::Serif},
		{"Cormorant Garamond", C::Serif},
		{"Libre Baskerville", C::Serif},
		// Handwriting
		{"Lobster", C::Handwriting},
		{"Pacifico", C::Handwriting},
		{"Dancing Script", C::Handwriting},
		{"Caveat", C::Handwriting},
		{"Permanent Marker", C::Handwriting},
		{"Satisfy", C::Handwriting},
		{"Great Vibes", C::Handwriting},
		{"Shadows Into Light", C::Handwriting},
		// Mono
		{"JetBrains Mono", C::Mono},
		{"Fira Code", C::Mono},
		{"Roboto Mono", C::Mono},
		{"Space Mono", C::Mono},
		{"Source Code Pro", C::Mono},
	};
	return catalog;
}

const CatalogFont *find_catalog_font(std::string_view family)
{
	auto equals_ci = [](std::string_view a, std::string_view b) {
		if (a.size() != b.size())
			return false;
		for (size_t i = 0; i < a.size(); ++i) {
			if (std::tolower(static_cast<unsigned char>(a[i])) !=
			    std::tolower(static_cast<unsigned char>(b[i])))
				return false;
		}
		return true;
	};
	for (const auto &f : google_font_catalog()) {
		if (equals_ci(f.family, family))
			return &f;
	}
	return nullptr;
}

const char *category_locale_key(FontCategory category)
{
	switch (category) {
	case FontCategory::Display:
		return "Font.Category.Display";
	case FontCategory::Sans:
		return "Font.Category.Sans";
	case FontCategory::Serif:
		return "Font.Category.Serif";
	case FontCategory::Handwriting:
		return "Font.Category.Handwriting";
	case FontCategory::Mono:
		return "Font.Category.Mono";
	}
	return "Font.Category.Sans";
}

} // namespace mdfx::fonts
