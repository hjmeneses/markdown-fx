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

#include <string>

namespace mdfx::fonts {

// Blocking HTTPS GET (call it from a worker thread). Windows: WinHTTP, so it does not depend on
// Qt's TLS plugins, which fail to initialize inside OBS. Elsewhere it reports "not supported".
bool http_get(const std::string &url, const std::string &user_agent, std::string &body, std::string &error);

} // namespace mdfx::fonts
