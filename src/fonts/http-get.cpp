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

// macOS / Linux: libcurl (OBS itself links it; system TLS, no Qt network plugins involved).
#include <curl/curl.h>

#include <mutex>

namespace mdfx::fonts {
namespace {

constexpr size_t kMaxBody = 16 * 1024 * 1024; // a font file is well under this
constexpr long kTimeoutS = 15;

size_t on_data(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	auto *body = static_cast<std::string *>(userdata);
	const size_t n = size * nmemb;
	if (body->size() + n > kMaxBody)
		return 0; // aborts the transfer (CURLE_WRITE_ERROR)
	body->append(ptr, n);
	return n;
}

} // namespace

bool http_get(const std::string &url, const std::string &user_agent, std::string &body, std::string &error)
{
	body.clear();
	if (url.rfind("https://", 0) != 0) {
		error = "invalid https URL";
		return false;
	}

	static std::once_flag init_once;
	std::call_once(init_once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

	CURL *curl = curl_easy_init();
	if (!curl) {
		error = "curl_easy_init failed";
		return false;
	}
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent.c_str());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, kTimeoutS);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L); // called from worker threads
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_data);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);

	const CURLcode rc = curl_easy_perform(curl);
	long status = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);

	if (rc != CURLE_OK) {
		error = rc == CURLE_WRITE_ERROR ? "response too large" : curl_easy_strerror(rc);
		return false;
	}
	if (status != 200) {
		error = "HTTP " + std::to_string(status);
		return false;
	}
	return true;
}

} // namespace mdfx::fonts

#endif
