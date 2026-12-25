#include "platform/Net.h"

#include "core/Log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <unistd.h>
#endif

namespace nl {
namespace net {

namespace {

#if !defined(_WIN32)
std::string g_ca_bundle;

std::string shell_quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}

std::string find_ca_bundle() {
  if (!g_ca_bundle.empty()) return g_ca_bundle;
  const char* candidates[] = {
      "/etc/ssl/certs/ca-certificates.crt",
      "/etc/pki/tls/certs/ca-bundle.crt",
      "/etc/ssl/cert.pem",
      "/usr/local/etc/openssl/cert.pem",
      "/private/etc/ssl/cert.pem",
      "/System/Library/OpenSSL/certs/cert.pem",
  };
  for (const char* c : candidates) {
    FILE* f = std::fopen(c, "r");
    if (f) { std::fclose(f); g_ca_bundle = c; return g_ca_bundle; }
  }
  return {};
}

// Run curl and capture stdout. Used on macOS/Unix where libcurl may not be
// linkable but the system curl binary always exists.
std::string curl_capture(const std::string& url, int timeout_s, int* out_status) {
  std::string ca = find_ca_bundle();
  std::string cmd = "curl -sS -L --connect-timeout 5 --max-time " + std::to_string(timeout_s);
  if (!ca.empty() && ca.find("/etc/ssl") == std::string::npos) cmd += " --cacert " + shell_quote(ca);
  cmd += " -w " + shell_quote("\n%{http_code}") + " " + shell_quote(url) + " 2>/dev/null";
  FILE* f = popen(cmd.c_str(), "r");
  if (!f) {
    if (out_status) *out_status = 0;
    return {};
  }
  std::string out;
  char buf[4096];
  while (std::fgets(buf, sizeof(buf), f)) {
    out += buf;
    if (out.size() > 8 * 1024 * 1024) break;  // feeds are small JSON
  }
  int rc = pclose(f);
  if (out_status) *out_status = 0;
  if (out.empty()) {
    (void)rc;
    return out;
  }
  // Split off the trailing status code line.
  size_t nl = out.find_last_of('\n');
  if (nl != std::string::npos && nl + 1 < out.size()) {
    std::string code = out.substr(nl + 1);
    while (!code.empty() && (code.back() == '\n' || code.back() == ' ')) code.pop_back();
    if (out_status) *out_status = std::atoi(code.c_str());
    out = out.substr(0, nl);
  }
  return out;
}
#endif // !_WIN32

#if defined(_WIN32)
// --- WinHTTP implementation ------------------------------------------------
std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring w(size_t(n), L'\0');
  if (MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n) != n) return {};
  return w;
}

struct UrlParts {
  std::wstring host;
  std::wstring path;
  INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
  bool secure = true;
};

bool parse_url(const std::string& url, UrlParts* out) {
  std::wstring w = widen(url);
  URL_COMPONENTS uc = {};
  uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = {0}, path[2048] = {0};
  uc.lpszHostName = host;
  uc.dwHostNameLength = 255;
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = 2047;
  if (!WinHttpCrackUrl(w.c_str(), DWORD(w.size()), 0, &uc)) return false;
  out->host = host;
  out->path = path;
  out->port = uc.nPort;
  out->secure = (uc.nScheme == INTERNET_SCHEME_HTTPS);
  return true;
}

struct WinHttpHandles {
  HINTERNET session = nullptr, connect = nullptr, request = nullptr;
  ~WinHttpHandles() {
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
  }
};

bool open_request(const std::string& url, WinHttpHandles* h, int timeout_ms) {
  UrlParts parts;
  if (!parse_url(url, &parts)) return false;
  h->session = WinHttpOpen(L"NewLeaf/1.1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!h->session) return false;
  WinHttpSetTimeouts(h->session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
  h->connect = WinHttpConnect(h->session, parts.host.c_str(), parts.port, 0);
  if (!h->connect) return false;
  DWORD flags = parts.secure ? WINHTTP_FLAG_SECURE : 0;
  std::wstring wpath = parts.path.empty() ? L"/" : parts.path;
  h->request = WinHttpOpenRequest(h->connect, L"GET", wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                  WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!h->request) return false;
  return true;
}
#endif

} // namespace

Response get(const std::string& url, int timeout_ms) {
  Response r;
  timeout_ms = std::max(1000, std::min(timeout_ms, 30000));
#if defined(_WIN32)
  WinHttpHandles h;
  if (!open_request(url, &h, timeout_ms)) {
    r.error = "Could not create HTTP request";
    return r;
  }
  if (!WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h.request, nullptr)) {
    r.error = "Request failed";
    return r;
  }
  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(h.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  r.status = int(status);
  DWORD avail = 0;
  do {
    avail = 0;
    if (!WinHttpQueryDataAvailable(h.request, &avail) || avail == 0) break;
    std::string chunk(avail, '\0');
    DWORD read = 0;
    if (!WinHttpReadData(h.request, chunk.data(), avail, &read) || read == 0) break;
    chunk.resize(read);
    r.body += chunk;
    if (r.body.size() > 8 * 1024 * 1024) break;
  } while (avail > 0);
  return r;
#else
  int timeout_s = std::max(1, (timeout_ms + 999) / 1000);
  int status = 0;
  r.body = curl_capture(url, timeout_s, &status);
  r.status = status;
  if (status == 0) r.error = "curl request failed";
  return r;
#endif
}

bool download(const std::string& url, const std::string& dest_path, int timeout_ms) {
  timeout_ms = std::max(1000, std::min(timeout_ms, 120000));
#if defined(_WIN32)
  WinHttpHandles h;
  if (!open_request(url, &h, timeout_ms)) return false;
  if (!WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h.request, nullptr))
    return false;
  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(h.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  if (status < 200 || status >= 300) return false;
  FILE* f = _wfopen(widen(dest_path).c_str(), L"wb");  // Unicode-safe path
  if (!f) return false;
  DWORD avail = 0;
  bool ok = true;
  size_t total = 0;
  do {
    avail = 0;
    if (!WinHttpQueryDataAvailable(h.request, &avail) || avail == 0) break;
    std::string chunk(avail, '\0');
    DWORD read = 0;
    if (!WinHttpReadData(h.request, chunk.data(), avail, &read) || read == 0) break;
    total += read;
    if (total > 512ull * 1024 * 1024) { ok = false; break; }
    if (std::fwrite(chunk.data(), 1, read, f) != read) { ok = false; break; }
  } while (avail > 0);
  if (std::fclose(f) != 0) ok = false;
  return ok;
#else
  int timeout_s = std::max(1, (timeout_ms + 999) / 1000);
  std::string ca = find_ca_bundle();
  std::string cmd = "curl -sS -L -f --connect-timeout 5 --max-time " + std::to_string(timeout_s);
  if (!ca.empty() && ca.find("/etc/ssl") == std::string::npos) cmd += " --cacert " + shell_quote(ca);
  cmd += " -o " + shell_quote(dest_path) + " " + shell_quote(url) + " 2>/dev/null";
  return system(cmd.c_str()) == 0;
#endif
}

std::string json_field(const std::string& json, const std::string& key) {
  std::string needle = "\"" + key + "\"";
  size_t p = json.find(needle);
  if (p == std::string::npos) return {};
  p = json.find(':', p);
  if (p == std::string::npos) return {};
  ++p;
  while (p < json.size() && (json[p] == ' ' || json[p] == '\n' || json[p] == '\t')) ++p;
  if (p >= json.size()) return {};
  if (json[p] == '"') {
    ++p;
    std::string out;
    for (size_t i = p; i < json.size(); ++i) {
      if (json[i] == '\\' && i + 1 < json.size()) { out += json[++i]; continue; }
      if (json[i] == '"') break;
      out += json[i];
    }
    return out;
  }
  // Numeric / literal.
  std::string out;
  for (size_t i = p; i < json.size(); ++i) {
    char c = json[i];
    if (c == ',' || c == '}' || c == '\n') break;
    out += c;
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
  return out;
}

bool available() {
#if defined(_WIN32)
  return true;
#else
  return true;
#endif
}

} // namespace net
} // namespace nl
