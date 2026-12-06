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

#include "split-text.hpp"

#include <cstdint>
#include <string>

namespace mdfx {
namespace {

// Length in bytes of the UTF-8 sequence that starts with b (1 for stray or invalid bytes, so
// malformed text still advances and is passed through as it is)
size_t sequence_length(unsigned char b)
{
	if (b < 0x80)
		return 1;
	if ((b & 0xE0) == 0xC0)
		return 2;
	if ((b & 0xF0) == 0xE0)
		return 3;
	if ((b & 0xF8) == 0xF0)
		return 4;
	return 1;
}

// Code point of the sequence at s (len bytes), only needed for the CJK test
uint32_t decode(const unsigned char *s, size_t len)
{
	switch (len) {
	case 2:
		return (uint32_t(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
	case 3:
		return (uint32_t(s[0] & 0x0F) << 12) | (uint32_t(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
	case 4:
		return (uint32_t(s[0] & 0x07) << 18) | (uint32_t(s[1] & 0x3F) << 12) | (uint32_t(s[2] & 0x3F) << 6) |
		       (s[3] & 0x3F);
	default:
		return s[0];
	}
}

} // namespace

void split_text_utf8(const char *text, const std::function<void(const char *)> &on_word,
		     const std::function<void(const char *)> &on_space)
{
	if (!text)
		return;
	const auto *s = reinterpret_cast<const unsigned char *>(text);
	std::string word;
	auto flush = [&] {
		if (!word.empty()) {
			on_word(word.c_str());
			word.clear();
		}
	};
	while (*s) {
		size_t len = sequence_length(*s);
		for (size_t k = 1; k < len; ++k) {
			if ((s[k] & 0xC0) != 0x80) { // truncated sequence: take the lead byte alone
				len = 1;
				break;
			}
		}
		const uint32_t c = decode(s, len);
		const std::string ch(reinterpret_cast<const char *>(s), len);
		if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') {
			flush();
			on_space(ch.c_str());
		} else if (c >= 0x4E00 && c <= 0x9FCC) { // CJK ideographs break anywhere
			flush();
			on_word(ch.c_str());
		} else {
			word += ch;
		}
		s += len;
	}
	flush();
}

} // namespace mdfx
