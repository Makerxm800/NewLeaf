// NewLeaf — minimal blocking HTTPS client.
//
// Windows uses WinHTTP; macOS uses NSURLSession via a small Obj-C++ bridge when
// available, otherwise the /usr/bin/curl fallback. Kept intentionally small: we
// only need "fetch a URL to a string with a timeout" and "download a file".
#pragma once

#include <string>

namespace nl {
namespace net {

struct Response {
  int status = 0;      // HTTP status, 0 on transport error
  std::string body;
  std::string error;
  bool ok() const { return status >= 200 && status < 300; }
};

// GET a URL and return its body as text. `timeout_ms` bounds the whole request.
Response get(const std::string& url, int timeout_ms = 8000);

// Download a URL to a local file. Returns true on a 2xx response.
bool download(const std::string& url, const std::string& dest_path, int timeout_ms = 30000);

// Extract the value of a JSON field, e.g. "\"version\": \"1.2.3\"".
std::string json_field(const std::string& json, const std::string& key);

// True when the network stack is usable on this machine.
bool available();

} // namespace net
} // namespace nl
