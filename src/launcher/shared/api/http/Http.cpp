#include "shared/api/http/Http.h"

#include <winhttp.h>

#include <vector>

#include "common/config/version/Version.h"

namespace launcher::http {

namespace {

struct Handle {
    HINTERNET h = nullptr;
    ~Handle() {
        if (h) WinHttpCloseHandle(h);
    }
};

struct Request {
    Handle session, connect, request;
    DWORD error = 0;
    int status = 0;
};

bool Send(const std::wstring& url, const wchar_t* headers, Request& r) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256], path[4096];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return r.error = GetLastError(), false;
    // a generic name: GitHub's API refuses requests without one
    r.session.h = WinHttpOpen(L"SA-Together-Launcher/" COOP_VERSION_STR, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!r.session.h) return r.error = GetLastError(), false;
    DWORD protocols = 0x00000200 | 0x00000800;  // TLS 1.1 and 1.2: Windows 7 has them off by default
    WinHttpSetOption(r.session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols);
    WinHttpSetTimeouts(r.session.h, 10000, 10000, 15000, 30000);
    r.connect.h = WinHttpConnect(r.session.h, host, uc.nPort, 0);
    if (!r.connect.h) return r.error = GetLastError(), false;
    r.request.h = WinHttpOpenRequest(r.connect.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                     uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r.request.h) return r.error = GetLastError(), false;
    if (!WinHttpSendRequest(r.request.h, headers ? headers : WINHTTP_NO_ADDITIONAL_HEADERS, headers ? (DWORD)-1L : 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(r.request.h, nullptr))
        return r.error = GetLastError(), false;
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(r.request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    r.status = (int)status;
    return true;
}

}  // namespace

Response Get(const std::wstring& url, const wchar_t* headers) {
    Response out;
    Request r;
    if (!Send(url, headers, r)) {
        out.error = r.error;
        return out;
    }
    out.status = r.status;
    std::vector<char> buf(64 * 1024);
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(r.request.h, buf.data(), (DWORD)buf.size(), &got)) {
            out.error = GetLastError();
            break;
        }
        if (!got) break;
        out.body.append(buf.data(), got);
    }
    return out;
}

bool Download(const std::wstring& url, const std::wstring& path, const std::function<void(uint64_t, uint64_t)>& progress,
              std::wstring& why) {
    Request r;
    if (!Send(url, nullptr, r)) return why = L"WinHTTP " + std::to_wstring(r.error), false;
    if (r.status != 200) return why = L"HTTP " + std::to_wstring(r.status), false;
    DWORD length = 0, size = sizeof length;
    uint64_t total = 0;
    if (WinHttpQueryHeaders(r.request.h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &length, &size, WINHTTP_NO_HEADER_INDEX))
        total = length;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return why = L"CreateFile " + std::to_wstring(GetLastError()), false;
    std::vector<char> buf(256 * 1024);
    uint64_t got = 0;
    bool ok = true;
    for (;;) {
        DWORD n = 0, written = 0;
        if (!WinHttpReadData(r.request.h, buf.data(), (DWORD)buf.size(), &n)) {
            why = L"WinHTTP " + std::to_wstring(GetLastError());
            ok = false;
            break;
        }
        if (!n) break;
        if (!WriteFile(file, buf.data(), n, &written, nullptr) || written != n) {
            why = L"WriteFile " + std::to_wstring(GetLastError());
            ok = false;
            break;
        }
        got += n;
        if (progress) progress(got, total);
    }
    CloseHandle(file);
    if (ok && total && got != total) {
        why = L"incomplete";
        ok = false;
    }
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

}  // namespace launcher::http
