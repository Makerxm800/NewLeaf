#include "app/Model.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace nl {

Version Version::parse(const std::string& s) {
  Version v;
  v.raw = s;
  // Find the first version-looking token. Build metadata (+...) does not affect
  // precedence; a prerelease suffix (-beta.1) sorts before the release.
  size_t begin = 0;
  while (begin < s.size() && (s[begin] < '0' || s[begin] > '9')) ++begin;
  if (begin >= s.size()) return v;
  size_t end = begin;
  while (end < s.size() && ((s[end] >= '0' && s[end] <= '9') || s[end] == '.' || s[end] == '-' ||
                            s[end] == '+' || (s[end] >= 'a' && s[end] <= 'z') ||
                            (s[end] >= 'A' && s[end] <= 'Z')))
    ++end;
  std::string token = s.substr(begin, end - begin);
  size_t plus = token.find('+');
  if (plus != std::string::npos) token.erase(plus);
  size_t dash = token.find('-');
  std::string core = dash == std::string::npos ? token : token.substr(0, dash);
  if (dash != std::string::npos) v.prerelease = token.substr(dash + 1);

  int parts[4] = {0, 0, 0, 0};
  int idx = 0;
  size_t i = 0;
  while (i < core.size() && idx < 4) {
    if (core[i] < '0' || core[i] > '9') break;
    long long val = 0;
    while (i < core.size() && core[i] >= '0' && core[i] <= '9') {
      val = val * 10 + (core[i] - '0');
      if (val > 1000000000LL) val = 1000000000LL;
      ++i;
    }
    parts[idx++] = int(val);
    if (i < core.size() && core[i] == '.') ++i;
    else break;
  }
  if (idx == 0) return v;
  v.valid = true;
  v.major = parts[0];
  v.minor = parts[1];
  v.patch = parts[2];
  v.build = parts[3];
  return v;
}

namespace {
bool numeric_part(const std::string& s) {
  if (s.empty()) return false;
  for (char c : s) if (c < '0' || c > '9') return false;
  return true;
}
int compare_prerelease(const std::string& a, const std::string& b) {
  if (a == b) return 0;
  if (a.empty()) return 1;   // release > prerelease
  if (b.empty()) return -1;
  size_t ai = 0, bi = 0;
  while (ai < a.size() || bi < b.size()) {
    size_t ad = a.find('.', ai), bd = b.find('.', bi);
    std::string ap = a.substr(ai, ad == std::string::npos ? std::string::npos : ad - ai);
    std::string bp = b.substr(bi, bd == std::string::npos ? std::string::npos : bd - bi);
    if (ap != bp) {
      bool an = numeric_part(ap), bn = numeric_part(bp);
      if (an && bn) return std::stoll(ap) < std::stoll(bp) ? -1 : 1;
      if (an != bn) return an ? -1 : 1;  // numeric identifiers sort first
      return ap < bp ? -1 : 1;
    }
    if (ad == std::string::npos && bd == std::string::npos) break;
    if (ad == std::string::npos) return -1;
    if (bd == std::string::npos) return 1;
    ai = ad + 1;
    bi = bd + 1;
  }
  return 0;
}
}  // namespace

bool Version::operator<(const Version& o) const {
  if (valid != o.valid) return !valid;
  if (major != o.major) return major < o.major;
  if (minor != o.minor) return minor < o.minor;
  if (patch != o.patch) return patch < o.patch;
  if (build != o.build) return build < o.build;
  return compare_prerelease(prerelease, o.prerelease) < 0;
}

bool Version::operator==(const Version& o) const {
  return valid == o.valid && major == o.major && minor == o.minor && patch == o.patch &&
         build == o.build && prerelease == o.prerelease;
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
    case UpdateState::OpenedExternal: return "Download opened";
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
  if (diff < 0) return "Just now";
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
