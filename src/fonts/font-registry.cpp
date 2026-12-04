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

#include "font-registry.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <map>
#include <mutex>
#include <set>

namespace mdfx::fonts {
namespace {

std::string lower(const std::string &s)
{
	std::string out = s;
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

std::mutex &registry_mutex()
{
	static std::mutex m;
	return m;
}

std::map<std::string, std::set<std::string>> &families()
{
	static std::map<std::string, std::set<std::string>> f;
	return f;
}

std::function<void(const std::string &)> &request_handler()
{
	static std::function<void(const std::string &)> h;
	return h;
}

std::atomic<uint64_t> g_epoch{0};

} // namespace

void add_family_files(const std::string &family, const std::vector<std::string> &paths)
{
	bool added = false;
	{
		std::lock_guard<std::mutex> lock(registry_mutex());
		auto &files = families()[lower(family)];
		for (const auto &p : paths)
			added |= files.insert(p).second;
	}
	if (added)
		g_epoch.fetch_add(1);
}

std::vector<std::string> font_files()
{
	std::lock_guard<std::mutex> lock(registry_mutex());
	std::vector<std::string> out;
	for (const auto &[_, files] : families())
		out.insert(out.end(), files.begin(), files.end());
	return out;
}

bool has_family(const std::string &family)
{
	std::lock_guard<std::mutex> lock(registry_mutex());
	auto it = families().find(lower(family));
	return it != families().end() && !it->second.empty();
}

std::map<std::string, std::string> &aliases()
{
	static std::map<std::string, std::string> m;
	return m;
}

void set_family_alias(const std::string &family, const std::string &platform_family)
{
	std::lock_guard<std::mutex> lock(registry_mutex());
	aliases()[lower(family)] = platform_family;
}

std::string family_alias(const std::string &family)
{
	std::lock_guard<std::mutex> lock(registry_mutex());
	auto it = aliases().find(lower(family));
	return it != aliases().end() ? it->second : family;
}

uint64_t font_epoch()
{
	return g_epoch.load();
}

void set_request_handler(std::function<void(const std::string &family)> handler)
{
	std::lock_guard<std::mutex> lock(registry_mutex());
	request_handler() = std::move(handler);
}

void request_family(const std::string &family)
{
	std::function<void(const std::string &)> h;
	{
		std::lock_guard<std::mutex> lock(registry_mutex());
		h = request_handler();
	}
	if (h)
		h(family);
}

} // namespace mdfx::fonts
