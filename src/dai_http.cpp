#include "dai_http.hpp"

#include <cstdio>

#ifdef _WIN32
#  include <windows.h>
#  include <winhttp.h>
#else
#  include <sys/wait.h>
#endif

namespace daihttp {

namespace {

/* Asset libraries ask every program to say who it is. */
#define DAI_HTTP_AGENT "Daidalos-Engine/1.0"

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

} // namespace

#ifdef _WIN32

namespace {

struct Handle {
    HINTERNET h;
    explicit Handle(HINTERNET handle) : h(handle) {}
    ~Handle() { if (h) WinHttpCloseHandle(h); }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
};

bool fail_win32(std::string *why, const char *what) {
    return fail(why, std::string(what) + " (win32 " + std::to_string(GetLastError()) + ")");
}

bool read_body(HINTERNET request, size_t max_bytes, std::vector<uint8_t> *body, std::string *why) {
    for (DWORD ready = 0;;) {
        if (!WinHttpQueryDataAvailable(request, &ready)) return fail_win32(why, "connection lost");
        if (!ready) return true;
        const size_t at = body->size();
        if (at + ready > max_bytes) return fail(why, "larger than allowed");
        body->resize(at + ready);
        DWORD got = 0;
        if (!WinHttpReadData(request, body->data() + at, ready, &got)) return fail_win32(why, "connection lost");
        body->resize(at + got);
    }
}

} // namespace

// WinHTTP ships with Windows, so a shipped editor needs no extra DLL.
bool get(const std::string &url, const Limits &limits, std::vector<uint8_t> *body, std::string *why) {
    body->clear();
    wchar_t wide[1024], host[256], path[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, wide, 1024)) return fail(why, "bad url");
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;      /* takes the query along: there is no separate field for it */
    parts.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wide, 0, 0, &parts)) return fail_win32(why, "bad url");

    Handle session(WinHttpOpen(L"" DAI_HTTP_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.h) return fail_win32(why, "no http session");
    // A clean Windows has never spoken TLS to anything, and its root
    // certificate store only fills up on demand - unless the client asks.
    // Without this the first call on a fresh install fails.
    DWORD logon = WINHTTP_AUTOLOGON_SECURITY_LEVEL_MEDIUM;
    WinHttpSetOption(session.h, WINHTTP_OPTION_AUTOLOGON_POLICY, &logon, sizeof(logon));
    const int wait = (int)limits.timeout_ms;
    WinHttpSetTimeouts(session.h, wait, wait, wait, wait);

    Handle connection(WinHttpConnect(session.h, host, parts.nPort, 0));
    if (!connection.h) return fail_win32(why, "connect failed");
    Handle request(WinHttpOpenRequest(connection.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
    if (!request.h) return fail_win32(why, "request failed");
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr))
        return fail_win32(why, "request failed");      /* 12175 = TLS handshake */
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) return fail(why, "http status " + std::to_string(status));
    return read_body(request.h, limits.max_bytes, body, why);
}

#else

// The shipped path is Windows. Dragging a TLS stack into the engine for the
// other systems would be the wrong trade: curl is on every machine that builds
// this, and being honest about the dependency beats implementing TLS badly.
bool get(const std::string &url, const Limits &limits, std::vector<uint8_t> *body, std::string *why) {
    body->clear();
    if (url.find_first_of("'\\\n\r") != std::string::npos) return fail(why, "bad url");   /* it goes through a shell */
    const std::string command = "curl -gfsSL --proto '=http,https' -A '" DAI_HTTP_AGENT "' --max-time " +
                                std::to_string((limits.timeout_ms + 999) / 1000) + " --max-filesize " +
                                std::to_string(limits.max_bytes) + " --url '" + url + "' 2>/dev/null";
    FILE *pipe = popen(command.c_str(), "r");
    if (!pipe) return fail(why, "cannot start curl");
    uint8_t part[65536];
    bool fits = true;
    for (size_t n; fits && (n = std::fread(part, 1, sizeof(part), pipe)) > 0;) {
        fits = body->size() + n <= limits.max_bytes;      /* a server need not announce the size */
        if (fits) body->insert(body->end(), part, part + n);
    }
    const int status = pclose(pipe);
    if (!fits) return fail(why, "larger than allowed");
    if (status == 0) return true;
    return fail(why, "curl failed, exit code " + std::to_string(WEXITSTATUS(status)));
}

#endif

} // namespace daihttp
