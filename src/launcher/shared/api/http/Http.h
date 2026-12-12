#pragma once
#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>

namespace launcher::http {

struct Response {
    DWORD error = 0;  // WinHTTP's, 0 when the server answered
    int status = 0;
    std::string body;
};

// A GET over WinHTTP (the system's proxy, redirects followed). Blocking: run it off the window's thread.
Response Get(const std::wstring& url, const wchar_t* headers = nullptr);

// Downloads url into path. progress(got, total) is called from this thread; total is 0 when the server gives no size.
bool Download(const std::wstring& url, const std::wstring& path, const std::function<void(uint64_t, uint64_t)>& progress,
              std::wstring& why);

}  // namespace launcher::http
