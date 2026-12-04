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

#include "http-get.hpp"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <iterator>
#include <memory>

namespace mdfx::fonts {
namespace {

constexpr size_t kMaxBody = 16 * 1024 * 1024; // a font file is well under this
constexpr int kTimeoutMs = 15000;

std::wstring widen(const std::string &s)
{
	if (s.empty())
		return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
	std::wstring out(static_cast<size_t>(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
	return out;
}

struct HInternetDeleter {
	void operator()(void *h) const
	{
		if (h)
			WinHttpCloseHandle(h);
	}
};
using Handle = std::unique_ptr<void, HInternetDeleter>;

std::string last_error(const char *what)
{
	return std::string(what) + " failed (" + std::to_string(GetLastError()) + ")";
}

} // namespace

bool http_get(const std::string &url, const std::string &user_agent, std::string &body, std::string &error)
{
	body.clear();
	const std::wstring wurl = widen(url);

	URL_COMPONENTS parts = {};
	parts.dwStructSize = sizeof(parts);
	wchar_t host[256] = {};
	wchar_t path[2048] = {};
	parts.lpszHostName = host;
	parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
	parts.lpszUrlPath = path;
	parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
	wchar_t extra[1024] = {};
	parts.lpszExtraInfo = extra;
	parts.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
	if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
		error = "invalid https URL";
		return false;
	}

	Handle session(WinHttpOpen(widen(user_agent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
				   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
	if (!session) {
		error = last_error("WinHttpOpen");
		return false;
	}
	WinHttpSetTimeouts(session.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);

	Handle connection(WinHttpConnect(session.get(), host, parts.nPort, 0));
	if (!connection) {
		error = last_error("WinHttpConnect");
		return false;
	}

	const std::wstring object = std::wstring(path) + extra;
	Handle request(WinHttpOpenRequest(connection.get(), L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
					  WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
	if (!request) {
		error = last_error("WinHttpOpenRequest");
		return false;
	}

	if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(request.get(), nullptr)) {
		error = last_error("HTTPS request");
		return false;
	}

	DWORD status = 0;
	DWORD status_size = sizeof(status);
	WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);
	if (status != 200) {
		error = "HTTP " + std::to_string(status);
		return false;
	}

	for (;;) {
		DWORD available = 0;
		if (!WinHttpQueryDataAvailable(request.get(), &available)) {
			error = last_error("WinHttpQueryDataAvailable");
			return false;
		}
		if (available == 0)
			break;
		if (body.size() + available > kMaxBody) {
			error = "response too large";
			return false;
		}
		const size_t offset = body.size();
		body.resize(offset + available);
		DWORD read = 0;
		if (!WinHttpReadData(request.get(), body.data() + offset, available, &read)) {
			error = last_error("WinHttpReadData");
			return false;
		}
		body.resize(offset + read);
	}
	return true;
}

} // namespace mdfx::fonts

#else

namespace mdfx::fonts {

bool http_get(const std::string &, const std::string &, std::string &body, std::string &error)
{
	body.clear();
	error = "font downloads are only supported on Windows";
	return false;
}

} // namespace mdfx::fonts

#endif
