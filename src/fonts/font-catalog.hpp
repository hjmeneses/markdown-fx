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

#include <string_view>
#include <vector>

namespace mdfx::fonts {

enum class FontCategory : int {
	Display = 0,
	Sans,
	Serif,
	Handwriting,
	Mono,
};

struct CatalogFont {
	const char *family;
	FontCategory category;
};

// Curated Google Fonts offered first in the font picker. Downloaded on demand.
const std::vector<CatalogFont> &google_font_catalog();

// Case-insensitive lookup; nullptr when the family is not in the catalog.
const CatalogFont *find_catalog_font(std::string_view family);

// Locale key for a category label (e.g. "Font.Category.Sans").
const char *category_locale_key(FontCategory category);

} // namespace mdfx::fonts
