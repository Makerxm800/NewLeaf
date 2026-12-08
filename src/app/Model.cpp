#include "app/Model.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace nl {

Version Version::parse(const std::string& s) {
  Version v;
  v.raw = s;
  // Extract up to four numeric components, ignoring prefixes like "v".
  int parts[4] = {0, 0, 0, 0};
  int idx = 0;
  size_t i = 0;
  while (i < s.size() && idx < 4) {
    while (i < s.size() && (s[i] < '0' || s[i] > '9')) ++i;
    if (i >= s.size()) break;
    int val = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
      val = val * 10 + (s[i] - '0');
      ++i;
    }
    parts[idx++] = val;
    while (i < s.size() && s[i] != '.' && (s[i] < '0' || s[i] > '9')) ++i;
    if (i < s.size() && s[i] == '.') ++i;
  }
  v.major = parts[0];
  v.minor = parts[1];
  v.patch = parts[2];
  v.build = parts[3];
  return v;
}

bool Version::operator<(const Version& o) const {
  if (major != o.major) return major < o.major;
  if (minor != o.minor) return minor < o.minor;
  if (patch != o.patch) return patch < o.patch;
  return build < o.build;
}

bool Version::operator==(const Version& o) const {
  return major == o.major && minor == o.minor && patch == o.patch && build == o.build;
}

const char* category_name(AppCategory c) {
  switch (c) {
    case AppCategory::Browser: return "Browser";
    case AppCategory::Developer: return "Developer";
    case AppCategory::Media: return "Media";
    case AppCategory::Productivity: return "Productivity";
    case AppCategory::Utility: return "Utility";
    case AppCategory::Security: return "Security";
    case AppCategory::Communication: return "Communication";
    case AppCategory::Other: return "Other";
  }
  return "Other";
}

const char* state_name(UpdateState s) {
  switch (s) {
    case UpdateState::UpToDate: return "Up to date";
    case UpdateState::UpdateAvailable: return "Update available";
    case UpdateState::Downloading: return "Downloading";
    case UpdateState::Installing: return "Installing";
    case UpdateState::Done: return "Updated";
    case UpdateState::Failed: return "Failed";
    case UpdateState::Ignored: return "Ignored";
    case UpdateState::Unknown: return "Unknown";
  }
  return "Unknown";
}

std::string format_bytes(uint64_t bytes) {
  const char* units[] = {"B", "KB", "MB", "GB", "TB"};
  double v = double(bytes);
  int u = 0;
  while (v >= 1024.0 && u < 4) {
    v /= 1024.0;
    ++u;
  }
  char buf[64];
  if (u == 0)
    std::snprintf(buf, sizeof(buf), "%.0f %s", v, units[u]);
  else if (v < 10.0)
    std::snprintf(buf, sizeof(buf), "%.1f %s", v, units[u]);
  else
    std::snprintf(buf, sizeof(buf), "%.0f %s", v, units[u]);
  return buf;
}

std::string format_relative_time(time_t when) {
  if (when == 0) return "Never";
  time_t now = std::time(nullptr);
  double diff = std::difftime(now, when);
  if (diff < 0) diff = 0;
  if (diff < 60) return "Just now";
  if (diff < 3600) {
    int m = int(diff / 60);
    return std::to_string(m) + (m == 1 ? " min ago" : " min ago");
  }
  if (diff < 86400) {
    int h = int(diff / 3600);
    return std::to_string(h) + (h == 1 ? " hour ago" : " hours ago");
  }
  if (diff < 86400 * 7) {
    int d = int(diff / 86400);
    return std::to_string(d) + (d == 1 ? " day ago" : " days ago");
  }
  return format_date(when);
}

std::string format_date(time_t when) {
  if (when == 0) return "—";
  struct tm tmv;
#if defined(_WIN32)
  localtime_s(&tmv, &when);
#else
  localtime_r(&when, &tmv);
#endif
  static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%s %d, %d", months[tmv.tm_mon % 12], tmv.tm_mday, tmv.tm_year + 1900);
  return buf;
}

std::string format_time(time_t when) {
  if (when == 0) return "";
  struct tm tmv;
#if defined(_WIN32)
  localtime_s(&tmv, &when);
#else
  localtime_r(&when, &tmv);
#endif
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  return buf;
}

} // namespace nl
