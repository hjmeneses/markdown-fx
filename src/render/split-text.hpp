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

#include <functional>

namespace mdfx {

// Same rules as litehtml::document_container::split_text (each white-space character is its own
// space, each CJK ideograph its own word, the rest runs into words), but on the UTF-8 bytes.
// litehtml's version goes through std::wstring: with the 16-bit wchar_t of Windows every character
// past U+FFFF (most emoji: 😀 🎮 🟢) is cut to 16 bits and drawn as a box.
void split_text_utf8(const char *text, const std::function<void(const char *)> &on_word,
		     const std::function<void(const char *)> &on_space);

} // namespace mdfx
