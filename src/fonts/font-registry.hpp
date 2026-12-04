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

// Thread-safe list of downloaded font files, shared by the UI (FontManager, Qt thread)
// and the renderer (RenderWorker thread). No Qt here.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mdfx::fonts {

// Registers the cached files of one family and bumps the epoch when anything new was added.
void add_family_files(const std::string &family, const std::vector<std::string> &paths);

// All registered font files (UTF-8 paths).
std::vector<std::string> font_files();

// True when the family has at least one registered file (case-insensitive).
bool has_family(const std::string &family);

// Static fonts cut from a variable font can carry a legacy family name ("Montserrat Thin") that
// fontconfig and Core Text register instead of the typographic one. Qt code asks for the name the
// platform knows through family_alias(); it returns the family itself when there is no alias.
// DirectWrite reads the typographic name, so the Direct2D renderer does not need it.
void set_family_alias(const std::string &family, const std::string &platform_family);
std::string family_alias(const std::string &family);

// Increases every time new font files are registered. Renderers rebuild their collection when it changes.
uint64_t font_epoch();

// A source asks for a catalog font it needs but that is not cached (e.g. a scene from another PC).
// The handler is installed by FontManager and must be cheap and thread-safe (it only queues work).
void set_request_handler(std::function<void(const std::string &family)> handler);
void request_family(const std::string &family);

} // namespace mdfx::fonts
