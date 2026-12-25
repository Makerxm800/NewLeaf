#include "platform/Platform.h"

#include "core/Log.h"
#include "platform/Net.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <csignal>
#include <sys/wait.h>
#include <sys/select.h>
#include <dirent.h>
#include <ApplicationServices/ApplicationServices.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#include <csignal>
#include <sys/wait.h>
#include <sys/select.h>
#endif

namespace nl {
namespace platform {

namespace {

#if defined(_WIN32)
// All internal paths are UTF-8 std::string; every Windows API call goes
// through the wide (W) variant so usernames/paths with non-ANSI characters
// work. v1.0.0 used the ANSI (A) APIs, which fail or mangle such paths.
std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring w(size_t(n), L'\0');
  if (MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n) != n) return {};
  return w;
}
std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(size_t(n), '\0');
  if (WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr) != n)
    return {};
  return out;
}
#endif

void mkdirs(const std::string& path) {
  if (path.empty()) return;
#if defined(_WIN32)
  std::string win_path = path;
  for (auto& c : win_path) if (c == '/') c = '\\';
  // Creates every missing component; ERROR_ALREADY_EXISTS is fine.
  SHCreateDirectoryExW(nullptr, widen(win_path).c_str(), nullptr);
#else
  std::string cur;
  for (size_t i = 0; i < path.size(); ++i) {
    cur += path[i];
    if (path[i] == '/') {
      if (cur.size() > 1) mkdir(cur.c_str(), 0755);
    }
  }
  mkdir(path.c_str(), 0755);
#endif
}

#if !defined(_WIN32)
std::string home_dir() {
  const char* h = getenv("HOME");
  if (h) return h;
  struct passwd* pw = getpwuid(getuid());
  if (pw) return pw->pw_dir;
  return "/tmp";
}
#endif


std::string lower_copy(std::string s) {
  for (auto& c : s) c = char(std::tolower((unsigned char)c));
  return s;
}

#if !defined(_WIN32)
// POSIX single-quote escaping for the few places that must use a shell
// (open/xdg-open/notify-send). Paths and URLs are data, never shell code.
std::string shell_quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}
#endif

AppCategory guess_category(const std::string& name, const std::string& publisher) {
  std::string n = lower_copy(name + " " + publisher);
  auto has = [&](const char* needle) { return n.find(needle) != std::string::npos; };
  if (has("chrome") || has("firefox") || has("microsoft edge") || has("brave") || has("opera") ||
      has("browser") || has("chromium"))
    return AppCategory::Browser;
  if (has("visual studio") || has("vscode") || has("code") || has("git") || has("python") ||
      has("node") || has("jdk") || has("java") || has("docker") || has("cmake") ||
      has("jetbrains") || has("android studio") || has("terminal"))
    return AppCategory::Developer;
  if (has("vlc") || has("spotify") || has("obs") || has("audacity") || has("media") ||
      has("codec") || has("photoshop") || has("gimp") || has("blender") || has("player"))
    return AppCategory::Media;
  if (has("office") || has("word") || has("excel") || has("notion") || has("obsidian") ||
      has("acrobat") || has("libreoffice") || has("notepad") || has("writer") || has("calc"))
    return AppCategory::Productivity;
  if (has("defender") || has("norton") || has("mcafee") || has("kaspersky") ||
      has("antivirus") || has("bitdefender") || has("security"))
    return AppCategory::Security;
  if (has("teams") || has("zoom") || has("discord") || has("skype") || has("whatsapp") ||
      has("telegram") || has("slack") || has("signal"))
    return AppCategory::Communication;
  if (has("7-zip") || has("winrar") || has("ccleaner") || has("powertoys") || has("driver") ||
      has("archive") || has("utility"))
    return AppCategory::Utility;
  return AppCategory::Other;
}

std::string glyph_for(const std::string& name) {
  std::string letters;
  bool start = true;
  for (char c : name) {
    if (std::isalnum((unsigned char)c)) {
      if (start) letters += char(std::toupper((unsigned char)c));
      start = false;
      if (letters.size() >= 2) break;
    } else {
      start = true;
    }
  }
  if (letters.size() == 1) {
    for (char c : name) {
      if (std::isalpha((unsigned char)c) && char(std::toupper((unsigned char)c)) != letters[0]) {
        letters += char(std::toupper((unsigned char)c));
        break;
      }
    }
  }
  if (letters.empty()) letters = "?";
  return letters;
}

#if defined(_WIN32)

// Read a REG_SZ value from an open key.
bool read_reg_string(HKEY key, const wchar_t* name, std::string* out) {
  wchar_t buf[1024] = {0};
  DWORD size = sizeof(buf) - sizeof(wchar_t);  // always leave room for NUL
  DWORD type = 0;
  LONG r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size);
  if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return false;
  buf[1023] = L'\0';
  std::wstring value(buf);
  if (type == REG_EXPAND_SZ) {
    wchar_t expanded[2048] = {0};
    DWORD n = ExpandEnvironmentStringsW(value.c_str(), expanded, 2048);
    if (n > 0 && n <= 2048) value = expanded;
  }
  *out = narrow(value);
  return true;
}

bool read_reg_dword(HKEY key, const wchar_t* name, DWORD* out) {
  DWORD size = sizeof(DWORD);
  DWORD type = 0;
  LONG r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(out), &size);
  return r == ERROR_SUCCESS && type == REG_DWORD;
}

std::vector<InstalledApp> scan_windows() {
  std::vector<InstalledApp> apps;
  struct Root {
    HKEY root;
    const wchar_t* path;
    REGSAM view;
  };
  Root roots[] = {
      {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", KEY_WOW64_64KEY},
      {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", KEY_WOW64_32KEY},
      {HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0},
  };
  for (const auto& r : roots) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(r.root, r.path, 0, KEY_READ | r.view, &key) != ERROR_SUCCESS) continue;
    DWORD index = 0;
    wchar_t sub[512];
    DWORD subLen = 512;
    while (RegEnumKeyExW(key, index++, sub, &subLen, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
      subLen = 512;
      HKEY item = nullptr;
      if (RegOpenKeyExW(key, sub, 0, KEY_READ | r.view, &item) != ERROR_SUCCESS) continue;
      std::string displayName, displayVersion, publisher, installLocation, uninstall, displayIcon;
      DWORD systemComponent = 0, windowsInstaller = 0;
      bool hasName = read_reg_string(item, L"DisplayName", &displayName);
      read_reg_string(item, L"DisplayVersion", &displayVersion);
      read_reg_string(item, L"Publisher", &publisher);
      read_reg_string(item, L"InstallLocation", &installLocation);
      read_reg_string(item, L"UninstallString", &uninstall);
      read_reg_string(item, L"DisplayIcon", &displayIcon);
      bool sysComp = read_reg_dword(item, L"SystemComponent", &systemComponent) && systemComponent == 1;
      DWORD estimatedKb = 0;
      bool hasEstimatedSize = read_reg_dword(item, L"EstimatedSize", &estimatedKb);
      RegCloseKey(item);
      if (!hasName || displayName.empty()) continue;
      if (sysComp) continue;
      // Skip obvious runtime/update entries.
      std::string lower = displayName;
      for (auto& c : lower) c = char(tolower((unsigned char)c));
      if (lower.find("update for") == 0 || lower.find("security update") == 0) continue;
      if (lower.find("redistributable") != std::string::npos) continue;

      InstalledApp a;
      a.name = displayName;
      a.publisher = publisher;
      a.installed_version = displayVersion.empty() ? "unknown" : displayVersion;
      a.install_path = installLocation;
      // Real icon: DisplayIcon first, else the uninstaller's exe icon.
      a.icon_source = displayIcon;
      if (a.icon_source.empty() && !uninstall.empty()) {
        std::string u = uninstall;
        if (!u.empty() && u.front() == '"') {
          size_t end = u.find('"', 1);
          if (end != std::string::npos) u = u.substr(1, end - 1);
        } else {
          size_t sp = u.find(".exe");
          if (sp != std::string::npos) u = u.substr(0, sp + 4);
        }
        if (u.size() > 4) a.icon_source = u;
      }
      a.icon_glyph = glyph_for(displayName);
      a.category = guess_category(displayName, publisher);
      a.id = "win:" + lower_copy(publisher) + ":" + lower_copy(displayName);
      if (hasEstimatedSize) a.installed_size = uint64_t(estimatedKb) * 1024ULL;
      a.state = UpdateState::Unknown;
      bool duplicate = false;
      for (const auto& existing : apps) if (existing.id == a.id) duplicate = true;
      if (!duplicate) apps.push_back(a);
      (void)windowsInstaller;
    }
    RegCloseKey(key);
  }
  return apps;
}
#endif // _WIN32

#if defined(__APPLE__)
// Read version keys from an Info.plist by shelling out to `defaults` (cheap and
// robust) with readability fallback via PlistBuddy.
std::string plist_value(const std::string& plist, const std::string& key) {
  std::string cmd = "defaults read " + shell_quote(plist) + " " + key + " 2>/dev/null";
  FILE* f = popen(cmd.c_str(), "r");
  if (!f) return {};
  char buf[512];
  std::string out;
  while (fgets(buf, sizeof(buf), f)) out += buf;
  pclose(f);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
  return out;
}

std::string plist_buddy(const std::string& plist, const std::string& key) {
  std::string cmd = "/usr/libexec/PlistBuddy -c " + shell_quote("Print :" + key) + " " + shell_quote(plist) + " 2>/dev/null";
  FILE* f = popen(cmd.c_str(), "r");
  if (!f) return {};
  char buf[512];
  std::string out;
  while (fgets(buf, sizeof(buf), f)) out += buf;
  pclose(f);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
  return out;
}

void scan_bundle_dir(const std::string& dir, std::vector<InstalledApp>& apps) {
  DIR* d = opendir(dir.c_str());
  if (!d) return;
  struct dirent* ent;
  while ((ent = readdir(d)) != nullptr) {
    std::string name = ent->d_name;
    if (name.size() < 5 || name.substr(name.size() - 4) != ".app") continue;
    std::string bundle = dir + "/" + name;
    std::string plist = bundle + "/Contents/Info.plist";
    if (!file_exists(plist)) continue;
    std::string dispName = plist_value(plist, "CFBundleDisplayName");
    if (dispName.empty()) dispName = plist_value(plist, "CFBundleName");
    if (dispName.empty()) dispName = name.substr(0, name.size() - 4);
    std::string version = plist_value(plist, "CFBundleShortVersionString");
    if (version.empty()) version = plist_buddy(plist, "CFBundleShortVersionString");
    std::string bundleId = plist_value(plist, "CFBundleIdentifier");
    std::string publisher;  // bundle category is not a publisher; do not fake one

    InstalledApp a;
    a.name = dispName;
    a.installed_version = version.empty() ? "unknown" : version;
    a.install_path = bundle;
    {
      std::string icon_file = plist_value(plist, "CFBundleIconFile");
      if (!icon_file.empty()) {
        if (icon_file.size() < 5 || icon_file.substr(icon_file.size() - 5) != ".icns")
          icon_file += ".icns";
        a.icon_source = bundle + "/Contents/Resources/" + icon_file;
      }
    }
    a.icon_glyph = glyph_for(dispName);
    a.category = guess_category(dispName, publisher);
    a.id = "mac:" + lower_copy(bundleId.empty() ? name : bundleId);
    a.state = UpdateState::Unknown;
    bool duplicate = false;
    for (const auto& existing : apps) if (existing.id == a.id) duplicate = true;
    if (!duplicate) apps.push_back(a);
  }
  closedir(d);
}

std::vector<InstalledApp> scan_macos() {
  std::vector<InstalledApp> apps;
  scan_bundle_dir("/Applications", apps);
  scan_bundle_dir("/System/Applications", apps);
  scan_bundle_dir(home_dir() + "/Applications", apps);
  return apps;
}
#endif // __APPLE__

#if defined(__linux__)
std::string desktop_value(const std::string& text, const char* key) {
  std::string prefix = std::string(key) + "=";
  size_t pos = 0;
  bool in_entry = false;
  while (pos < text.size()) {
    size_t eol = text.find('\n', pos);
    std::string line = text.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == "[Desktop Entry]") in_entry = true;
    else if (!line.empty() && line.front() == '[') in_entry = false;
    else if (in_entry && line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
    if (eol == std::string::npos) break;
    pos = eol + 1;
  }
  return {};
}

void scan_desktop_dir(const std::string& dir, std::vector<InstalledApp>& apps,
                      std::set<std::string>& seen) {
  DIR* d = opendir(dir.c_str());
  if (!d) return;
  struct dirent* ent;
  while ((ent = readdir(d)) != nullptr) {
    std::string file = ent->d_name;
    if (file.size() < 9 || file.substr(file.size() - 8) != ".desktop") continue;
    std::string path = dir + "/" + file;
    std::string text;
    if (!read_file(path, &text)) continue;
    if (desktop_value(text, "Type") != "Application") continue;
    if (lower_copy(desktop_value(text, "NoDisplay")) == "true") continue;
    std::string name = desktop_value(text, "Name");
    if (name.empty()) continue;
    std::string id = "linux:" + lower_copy(file.substr(0, file.size() - 8));
    if (!seen.insert(id).second) continue;
    InstalledApp a;
    a.id = id;
    a.name = name;
    a.publisher = desktop_value(text, "X-Flatpak") == "" ? "" : "Flatpak";
    // NOTE: the .desktop "Version" key is the desktop-entry spec version
    // (usually 1.0), not the app version. Only AppImage records a real one.
    a.installed_version = desktop_value(text, "X-AppImage-Version");
    if (a.installed_version.empty()) a.installed_version = "unknown";
    a.install_path = path;
    a.icon_source = desktop_value(text, "Icon");
    a.icon_glyph = glyph_for(name);
    a.category = guess_category(name + " " + desktop_value(text, "Categories"), a.publisher);
    a.state = UpdateState::Unknown;
    apps.push_back(a);
  }
  closedir(d);
}

std::vector<InstalledApp> scan_linux() {
  std::vector<InstalledApp> apps;
  std::set<std::string> seen;
  const char* xdg = getenv("XDG_DATA_HOME");
  scan_desktop_dir(xdg && *xdg ? std::string(xdg) + "/applications"
                               : home_dir() + "/.local/share/applications", apps, seen);
  scan_desktop_dir("/usr/local/share/applications", apps, seen);
  scan_desktop_dir("/usr/share/applications", apps, seen);
  scan_desktop_dir("/var/lib/flatpak/exports/share/applications", apps, seen);
  scan_desktop_dir(home_dir() + "/.local/share/flatpak/exports/share/applications", apps, seen);
  std::sort(apps.begin(), apps.end(), [](const InstalledApp& a, const InstalledApp& b) {
    return lower_copy(a.name) < lower_copy(b.name);
  });
  return apps;
}
#endif

} // namespace

OS os() {
#if defined(_WIN32)
  return OS::Windows;
#elif defined(__APPLE__)
  return OS::macOS;
#elif defined(__linux__)
  return OS::Linux;
#else
  return OS::Unknown;
#endif
}

std::string chrome_feed_url(bool beta) {
  const char* channel = beta ? "beta" : "stable";
#if defined(_WIN32)
  return std::string("https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/") +
         channel + "/versions?page_size=1";
#elif defined(__APPLE__)
  return std::string("https://versionhistory.googleapis.com/v1/chrome/platforms/mac/channels/") +
         channel + "/versions?page_size=1";
#else
  return std::string("https://versionhistory.googleapis.com/v1/chrome/platforms/linux/channels/") +
         channel + "/versions?page_size=1";
#endif
}

namespace {
// Value of the first "key":"value" string field at or after `from`.
std::string json_string_after(const std::string& json, const char* key, size_t from,
                              size_t* value_end = nullptr) {
  std::string needle = std::string("\"") + key + "\"";
  size_t p = json.find(needle, from);
  if (p == std::string::npos) return {};
  p = json.find(':', p + needle.size());
  if (p == std::string::npos) return {};
  ++p;
  while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\n')) ++p;
  if (p >= json.size() || json[p] != '"') return {};
  size_t begin = ++p;
  while (p < json.size() && json[p] != '"') {
    if (json[p] == '\\' && p + 1 < json.size()) ++p;
    ++p;
  }
  if (value_end) *value_end = p;
  return json.substr(begin, p - begin);
}

// Walk the Edge feed for one product/channel; returns newest matching
// version and (optionally) its artifact download URL.
std::string edge_lookup(const std::string& json, const std::string& product,
                        const std::string& platform_name, const std::string& arch,
                        std::string* artifact_url) {
  size_t pos = 0;
  while (true) {
    size_t value_end = 0;
    std::string prod = json_string_after(json, "Product", pos, &value_end);
    if (prod.empty()) return {};
    size_t next = json.find("\"Product\"", value_end);
    if (prod == product) {
      std::string best, best_url;
      size_t rpos = value_end;
      while (true) {
        size_t pend = 0;
        std::string plat = json_string_after(json, "Platform", rpos, &pend);
        if (plat.empty() || (next != std::string::npos && pend > next)) break;
        std::string release_arch = json_string_after(json, "Architecture", pend);
        std::string version = json_string_after(json, "ProductVersion", pend);
        if (plat == platform_name && release_arch == arch && Version::parse(version).valid &&
            (best.empty() || Version::parse(best) < Version::parse(version))) {
          best = version;
          // Artifact Location lives inside this release object.
          size_t rel_end = json.find("\"Platform\"", pend);
          std::string loc = json_string_after(json, "Location", pend);
          size_t loc_pos = json.find("\"Location\"", pend);
          if (!loc.empty() && (rel_end == std::string::npos || loc_pos < rel_end))
            best_url = loc;
          else
            best_url.clear();
        }
        rpos = pend;
      }
      if (artifact_url) *artifact_url = best_url;
      return best;
    }
    if (next == std::string::npos) return {};
    pos = next;
  }
}
}  // namespace

std::string parse_edge_version(const std::string& json, const std::string& product,
                               const std::string& platform_name, const std::string& arch) {
  return edge_lookup(json, product, platform_name, arch, nullptr);
}

std::string parse_edge_stable_version(const std::string& json, const std::string& platform_name,
                                      const std::string& arch) {
  return edge_lookup(json, "Stable", platform_name, arch, nullptr);
}

std::string parse_edge_artifact_url(const std::string& json, const std::string& product,
                                    const std::string& platform_name, const std::string& arch) {
  std::string url;
  edge_lookup(json, product, platform_name, arch, &url);
  return url;
}

namespace {
void edge_platform_arch(const char** plat, const char** arch) {
#if defined(_WIN32)
  *plat = "Windows";
#if defined(_M_ARM64)
  *arch = "arm64";
#else
  *arch = "x64";
#endif
#elif defined(__APPLE__)
  *plat = "MacOS";
  *arch = "universal";
#else
  *plat = "Linux";
  *arch = "x64";
#endif
}
}  // namespace

UpdateInfo feed_info(const InstalledApp& app, bool include_prerelease) {
  UpdateInfo info;
  info.channel = include_prerelease ? "Beta" : "Stable";
  std::string name = lower_copy(app.name);
  if (name == "google chrome" || name == "chrome") {
    info.known_feed = true;
    info.download_url = include_prerelease ? "https://www.google.com/chrome/beta/"
                                           : "https://www.google.com/chrome/";
#if defined(_WIN32)
    info.installer_url = include_prerelease
        ? "https://dl.google.com/chrome/install/beta/chrome_installer.exe"
        : "https://dl.google.com/chrome/install/latest/chrome_installer.exe";
#elif defined(__APPLE__)
    info.installer_url = include_prerelease
        ? "https://dl.google.com/chrome/mac/universal/beta/GGRO/googlechrome.dmg"
        : "https://dl.google.com/chrome/mac/universal/stable/GGRO/googlechrome.dmg";
#else
    info.installer_url = include_prerelease
        ? "https://dl.google.com/linux/direct/google-chrome-beta_current_amd64.deb"
        : "https://dl.google.com/linux/direct/google-chrome-stable_current_amd64.deb";
#endif
  } else if (name == "microsoft edge" || name == "edge") {
    info.known_feed = true;
    info.download_url = include_prerelease
        ? "https://www.microsoft.com/edge/download/insider?form=MA13FJ"
        : "https://www.microsoft.com/edge/download";
    // installer_url comes from the feed's artifact Location at lookup time.
  } else if (name == "mozilla firefox" || name == "firefox") {
    info.known_feed = true;
    info.download_url = include_prerelease
        ? "https://www.mozilla.org/firefox/channel/desktop/#beta"
        : "https://www.mozilla.org/firefox/download/thanks/";
    const char* product = include_prerelease ? "firefox-beta-latest-ssl" : "firefox-latest-ssl";
#if defined(_WIN32)
    const char* os = "win64";
#elif defined(__APPLE__)
    const char* os = "osx";
#else
    const char* os = "linux64";
#endif
    info.installer_url = std::string("https://download.mozilla.org/?product=") + product +
                         "&os=" + os + "&lang=en-US";
  }
  return info;
}

UpdateInfo lookup_update(const InstalledApp& app, bool include_prerelease) {
  if (app.is_demo) {
    UpdateInfo info = feed_info(app, include_prerelease);
    info.known_feed = true;
    info.latest_version = app.latest_version;
    if (info.download_url.empty()) info.download_url = app.update_url;
    return info;
  }
  UpdateInfo info = feed_info(app, include_prerelease);
  if (!info.known_feed) return info;
  std::string name = lower_copy(app.name);
  std::string url, key;
  bool edge = false;
  if (name == "google chrome" || name == "chrome") {
    url = chrome_feed_url(include_prerelease);
    key = "version";
  } else if (name == "microsoft edge" || name == "edge") {
    url = "https://edgeupdates.microsoft.com/api/products?view=enterprise";
    edge = true;
  } else {
    url = "https://product-details.mozilla.org/1.0/firefox_versions.json";
    key = include_prerelease ? "LATEST_FIREFOX_DEVEL_VERSION" : "LATEST_FIREFOX_VERSION";
  }
  auto resp = net::get(url, 5000);
  if (!resp.ok() || resp.body.empty()) return info;
  std::string version;
  if (edge) {
    const char* plat = nullptr;
    const char* arch = nullptr;
    edge_platform_arch(&plat, &arch);
    const char* product = include_prerelease ? "Beta" : "Stable";
    version = parse_edge_version(resp.body, product, plat, arch);
    std::string artifact = parse_edge_artifact_url(resp.body, product, plat, arch);
    if (!artifact.empty()) info.installer_url = artifact;
  } else {
    version = net::json_field(resp.body, key.c_str());
    if (version.empty() && include_prerelease)
      version = net::json_field(resp.body, "FIREFOX_DEVEDITION");
  }
  if (Version::parse(version).valid) info.latest_version = version;
  return info;
}

std::string os_name() {
  switch (os()) {
    case OS::Windows: return "Windows";
    case OS::macOS: return "macOS";
    case OS::Linux: return "Linux";
    default: return "Unknown";
  }
}

std::vector<InstalledApp> enumerate_installed_apps() {
  // Real detection only. Demo data belongs in the harness/tests and must
  // never be presented to a user as software on their machine.
#if defined(_WIN32)
  return scan_windows();
#elif defined(__APPLE__)
  return scan_macos();
#elif defined(__linux__)
  return scan_linux();
#else
  return {};
#endif
}

std::string lookup_latest_version(const InstalledApp& app) {
  return lookup_update(app).latest_version;
}

std::string config_dir() {
  if (const char* override_dir = getenv("NEWLEAF_CONFIG_DIR"); override_dir && *override_dir) {
    mkdirs(override_dir);
    return override_dir;
  }
#if defined(_WIN32)
  wchar_t buf[MAX_PATH] = {0};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) {
    std::string p = narrow(buf) + "\\NewLeaf";
    mkdirs(p);
    return p;
  }
  return ".";
#elif defined(__APPLE__)
  std::string p = home_dir() + "/Library/Application Support/NewLeaf";
  mkdirs(p);
  return p;
#else
  std::string p = home_dir() + "/.config/NewLeaf";
  mkdirs(p);
  return p;
#endif
}

std::string data_dir() {
  if (const char* override_dir = getenv("NEWLEAF_CONFIG_DIR"); override_dir && *override_dir) {
    std::string p = std::string(override_dir) + "/data";
    mkdirs(p);
    return p;
  }
#if defined(_WIN32)
  wchar_t buf[MAX_PATH] = {0};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf))) {
    std::string p = narrow(buf) + "\\NewLeaf\\data";
    mkdirs(p);
    return p;
  }
  return config_dir();
#elif defined(__APPLE__)
  std::string p = home_dir() + "/Library/Application Support/NewLeaf/data";
  mkdirs(p);
  return p;
#else
  std::string p = home_dir() + "/.local/share/NewLeaf";
  mkdirs(p);
  return p;
#endif
}

void ensure_dir(const std::string& path) { mkdirs(path); }

bool file_exists(const std::string& path) {
#if defined(_WIN32)
  DWORD a = GetFileAttributesW(widen(path).c_str());
  return a != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return stat(path.c_str(), &st) == 0;
#endif
}

bool read_file(const std::string& path, std::string* out) {
  if (!out) return false;
  out->clear();
#if defined(_WIN32)
  HANDLE h = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size{};
  if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > 64 * 1024 * 1024) {
    CloseHandle(h);
    return false;  // refuse absurd/corrupt state files instead of OOM
  }
  out->resize(size_t(size.QuadPart));
  DWORD read = 0;
  bool ok = out->empty() ||
            (ReadFile(h, out->data(), DWORD(out->size()), &read, nullptr) &&
             read == out->size());
  CloseHandle(h);
  if (!ok) out->clear();
  return ok;
#else
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamoff size = f.tellg();
  if (size < 0 || size > 64 * 1024 * 1024) return false;
  f.seekg(0);
  out->resize(size_t(size));
  if (size > 0 && !f.read(out->data(), size)) { out->clear(); return false; }
  return true;
#endif
}

bool write_file(const std::string& path, const std::string& contents) {
  // Write-then-rename so a crash cannot leave a half-written settings file.
  std::string tmp = path + ".tmp";
#if defined(_WIN32)
  {
    HANDLE h = CreateFileW(widen(tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = contents.empty() ||
              (WriteFile(h, contents.data(), DWORD(contents.size()), &written, nullptr) &&
               written == contents.size());
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) return false;
  }
  return MoveFileExW(widen(tmp).c_str(), widen(path).c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(contents.data(), std::streamsize(contents.size()));
    f.flush();
    if (!f) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
}

bool launch_installer(const std::string& path) {
  if (path.empty() || !file_exists(path)) return false;
#if defined(_WIN32)
  std::wstring wpath = widen(path);
  SHELLEXECUTEINFOW sei = {};
  sei.cbSize = sizeof(sei);
  sei.fMask = SEE_MASK_NOCLOSEPROCESS;
  sei.lpVerb = L"open";
  sei.lpFile = wpath.c_str();
  sei.nShow = SW_SHOWNORMAL;
  bool ok = ShellExecuteExW(&sei) != 0;
  if (sei.hProcess) CloseHandle(sei.hProcess);
  return ok;
#elif defined(__APPLE__)
  std::string cmd = "open " + shell_quote(path) + " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#else
  std::string cmd = "xdg-open " + shell_quote(path) + " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#endif
}

bool open_path(const std::string& path) { return launch_installer(path); }

bool open_url(const std::string& url) {
  // Only web URLs may leave the app; never file:, shell schemes, or raw paths.
  if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) return false;
#if defined(_WIN32)
  return ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL) >
         (HINSTANCE)32;
#elif defined(__APPLE__)
  std::string cmd = "open " + shell_quote(url) + " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#else
  std::string cmd = "xdg-open " + shell_quote(url) + " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#endif
}

bool notify(const std::string& title, const std::string& body) {
#if defined(__APPLE__)
  auto applescript_string = [](const std::string& v) {
    std::string out = "\"";
    for (char c : v) {
      if (c == '"' || c == '\\') out += '\\';
      out += c;
    }
    return out + "\"";
  };
  std::string script = "display notification " + applescript_string(body) + " with title " +
                       applescript_string(title);
  std::string cmd = "osascript -e " + shell_quote(script) + " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#elif defined(__linux__)
  std::string cmd = "notify-send " + shell_quote(title) + " " + shell_quote(body) +
                    " >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#else
  return tray_notify(title, body);
#endif
}

std::string executable_path() {
#if defined(_WIN32)
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
  if (n == 0 || n >= buf.size()) return {};
  buf.resize(n);
  return narrow(buf);
#elif defined(__APPLE__)
  char buf[4096] = {0};
  uint32_t size = sizeof(buf);
  return _NSGetExecutablePath(buf, &size) == 0 ? std::string(buf) : std::string();
#elif defined(__linux__)
  char buf[4096] = {0};
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  return n > 0 ? std::string(buf, size_t(n)) : std::string();
#else
  return {};
#endif
}

bool set_launch_at_login(bool enabled) {
  std::string exe = executable_path();
  if (exe.empty()) return false;
#if defined(_WIN32)
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                    KEY_SET_VALUE, &key) != ERROR_SUCCESS)
    return false;
  LONG result;
  if (enabled) {
    std::wstring quoted = L"\"" + widen(exe) + L"\"";
    result = RegSetValueExW(key, L"NewLeaf", 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(quoted.c_str()),
                            DWORD((quoted.size() + 1) * sizeof(wchar_t)));
  } else {
    result = RegDeleteValueW(key, L"NewLeaf");
    if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
  }
  RegCloseKey(key);
  return result == ERROR_SUCCESS;
#elif defined(__APPLE__)
  std::string dir = home_dir() + "/Library/LaunchAgents";
  mkdirs(dir);
  std::string path = dir + "/app.newleaf.updater.plist";
  if (!enabled) return std::remove(path.c_str()) == 0 || !file_exists(path);
  auto xml_escape = [](std::string v) {
    std::string out;
    for (char c : v) {
      if (c == '&') out += "&amp;";
      else if (c == '<') out += "&lt;";
      else if (c == '>') out += "&gt;";
      else out += c;
    }
    return out;
  };
  std::string plist =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
      "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
      "<plist version=\"1.0\"><dict>"
      "<key>Label</key><string>app.newleaf.updater</string>"
      "<key>ProgramArguments</key><array><string>" + xml_escape(exe) + "</string></array>"
      "<key>RunAtLoad</key><true/>"
      "</dict></plist>\n";
  return write_file(path, plist);
#elif defined(__linux__)
  std::string dir = home_dir() + "/.config/autostart";
  mkdirs(dir);
  std::string path = dir + "/newleaf.desktop";
  if (!enabled) return std::remove(path.c_str()) == 0 || !file_exists(path);
  std::string desktop =
      "[Desktop Entry]\nType=Application\nName=NewLeaf\nExec=\"" + exe +
      "\"\nX-GNOME-Autostart-enabled=true\n";
  return write_file(path, desktop);
#else
  (void)enabled;
  return false;
#endif
}

bool system_prefers_dark() {
#if defined(_WIN32)
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER,
                    L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ,
                    &key) == ERROR_SUCCESS) {
    DWORD value = 1, size = sizeof(value), type = 0;
    LONG r = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type,
                              reinterpret_cast<LPBYTE>(&value), &size);
    RegCloseKey(key);
    if (r == ERROR_SUCCESS) return value == 0;
  }
  return false;
#elif defined(__APPLE__)
  FILE* f = popen(
      "defaults read -g AppleInterfaceStyle 2>/dev/null", "r");
  if (!f) return false;
  char buf[32] = {0};
  bool got = fgets(buf, sizeof(buf), f) != nullptr;
  pclose(f);
  return got && std::strncmp(buf, "Dark", 4) == 0;
#elif defined(__linux__)
  FILE* f = popen("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null", "r");
  if (!f) return false;
  char buf[64] = {0};
  bool got = fgets(buf, sizeof(buf), f) != nullptr;
  pclose(f);
  return got && std::strstr(buf, "dark") != nullptr;
#else
  return false;
#endif
}

bool system_accent_available() { return true; }

int cpu_count() {
  unsigned n = std::thread::hardware_concurrency();
  return n == 0 ? 4 : int(n);
}

std::string machine_id() {
#if defined(_WIN32)
  DWORD serial = 0;
  if (GetVolumeInformationW(L"C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0)) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%08x", unsigned(serial));
    return buf;
  }
  return "windows";
#elif defined(__APPLE__)
  char buf[256];
  size_t len = sizeof(buf);
  int mib[2] = {CTL_HW, HW_MACHINE};
  sysctl(mib, 2, buf, &len, nullptr, 0);
  return std::string("mac");
#else
  char buf[256] = {0};
  gethostname(buf, sizeof(buf));
  return std::string(buf);
#endif
}

// ---------------------------------------------------------------------------
// System tray. Windows gets a real tray icon (hidden message window +
// Shell_NotifyIcon, right-click menu Open / Check for updates / Quit).
// macOS/Linux report unsupported instead of faking one.
// ---------------------------------------------------------------------------
#if defined(_WIN32)
namespace {
HWND g_tray_hwnd = nullptr;
bool g_tray_visible = false;
TrayAction g_tray_action = TrayAction::None;
constexpr UINT kTrayMsg = WM_APP + 41;
constexpr UINT kTrayId = 1;

LRESULT CALLBACK tray_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == kTrayMsg) {
    if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP) {
      g_tray_action = TrayAction::Restore;
    } else if (lp == WM_RBUTTONUP) {
      POINT pt;
      GetCursorPos(&pt);
      HMENU menu = CreatePopupMenu();
      AppendMenuW(menu, MF_STRING, 1, L"Open NewLeaf");
      AppendMenuW(menu, MF_STRING, 2, L"Check for updates");
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(menu, MF_STRING, 3, L"Quit NewLeaf");
      SetForegroundWindow(hwnd);
      int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
      DestroyMenu(menu);
      if (cmd == 1) g_tray_action = TrayAction::Restore;
      else if (cmd == 2) g_tray_action = TrayAction::Check;
      else if (cmd == 3) g_tray_action = TrayAction::Quit;
    }
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

bool tray_ensure_window() {
  if (g_tray_hwnd) return true;
  static const wchar_t* kClass = L"NewLeafTrayWindow";
  WNDCLASSW wc = {};
  wc.lpfnWndProc = tray_wnd_proc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);  // already-registered is fine
  g_tray_hwnd = CreateWindowExW(0, kClass, L"NewLeaf", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
  return g_tray_hwnd != nullptr;
}

NOTIFYICONDATAW tray_data() {
  NOTIFYICONDATAW nid = {};
  nid.cbSize = sizeof(nid);
  nid.hWnd = g_tray_hwnd;
  nid.uID = kTrayId;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = kTrayMsg;
  nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
  if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
  wcscpy_s(nid.szTip, L"NewLeaf — software updater");
  return nid;
}
}  // namespace

bool tray_supported() { return true; }

bool tray_show() {
  if (!tray_ensure_window()) return false;
  if (g_tray_visible) return true;
  NOTIFYICONDATAW nid = tray_data();
  g_tray_visible = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
  if (g_tray_visible) {
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
  }
  return g_tray_visible;
}

void tray_hide() {
  if (!g_tray_visible || !g_tray_hwnd) return;
  NOTIFYICONDATAW nid = tray_data();
  Shell_NotifyIconW(NIM_DELETE, &nid);
  g_tray_visible = false;
}

TrayAction tray_poll() {
  if (!g_tray_hwnd) return TrayAction::None;
  MSG msg;
  while (PeekMessageW(&msg, g_tray_hwnd, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  TrayAction a = g_tray_action;
  g_tray_action = TrayAction::None;
  return a;
}

bool tray_notify(const std::string& title, const std::string& body) {
  bool was_visible = g_tray_visible;
  if (!tray_show()) return false;
  NOTIFYICONDATAW nid = tray_data();
  nid.uFlags |= NIF_INFO;
  nid.dwInfoFlags = NIIF_INFO;
  std::wstring wtitle = widen(title);
  std::wstring wbody = widen(body);
  wcsncpy_s(nid.szInfoTitle, wtitle.c_str(), _TRUNCATE);
  wcsncpy_s(nid.szInfo, wbody.c_str(), _TRUNCATE);
  bool ok = Shell_NotifyIconW(NIM_MODIFY, &nid) != FALSE;
  if (!was_visible) {
    // Keep the icon while the balloon shows; App hides it on restore/quit
    // paths, and a lingering icon with a working menu is harmless.
  }
  return ok;
}
#else
bool tray_supported() { return false; }
bool tray_show() { return false; }
void tray_hide() {}
TrayAction tray_poll() { return TrayAction::None; }
bool tray_notify(const std::string&, const std::string&) { return false; }
#endif

// ---------------------------------------------------------------------------
// Argument-array process runner (no shell, timeout, captured output).
// ---------------------------------------------------------------------------
#if defined(_WIN32)
namespace {
std::wstring quote_arg(const std::string& a) {
  std::wstring w = widen(a);
  if (w.find_first_of(L" \t\"") == std::wstring::npos) return w;
  std::wstring out = L"\"";
  for (wchar_t ch : w) {
    if (ch == L'"') out += L'\\';
    out += ch;
  }
  out += L'"';
  return out;
}
}  // namespace

std::string find_executable(const std::string& name) {
  std::wstring wname = widen(name);
  wchar_t buf[MAX_PATH] = {0};
  DWORD n = SearchPathW(nullptr, wname.c_str(), L".exe", MAX_PATH, buf, nullptr);
  if (n > 0 && n < MAX_PATH) return narrow(buf);
  // Known per-user locations not always on PATH.
  const char* local = getenv("LOCALAPPDATA");
  const char* home = getenv("USERPROFILE");
  std::vector<std::string> dirs;
  if (local) {
    dirs.push_back(std::string(local) + "\\Microsoft\\WindowsApps");
    dirs.push_back(std::string(local) + "\\Programs");
  }
  if (home) {
    dirs.push_back(std::string(home) + "\\scoop\\shims");
    dirs.push_back(std::string(home) + "\\.cargo\\bin");
    dirs.push_back(std::string(home) + "\\.dotnet\\tools");
    dirs.push_back(std::string(home) + "\\AppData\\Roaming\\npm");
  }
  dirs.push_back("C:\\ProgramData\\chocolatey\\bin");
  for (const auto& d : dirs) {
    std::string cand = d + "\\" + name + ".exe";
    if (file_exists(cand)) return cand;
    cand = d + "\\" + name + ".cmd";
    if (file_exists(cand)) return cand;
  }
  return {};
}

int run_command(const std::vector<std::string>& args, int timeout_ms, std::string* output) {
  if (args.empty()) return -1;
  if (output) output->clear();
  SECURITY_ATTRIBUTES sa = {};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;
  HANDLE read_pipe = nullptr, write_pipe = nullptr;
  if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return -1;
  SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
  std::wstring cmdline;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i) cmdline += L' ';
    cmdline += quote_arg(args[i]);
  }
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = write_pipe;
  si.hStdError = write_pipe;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi = {};
  std::vector<wchar_t> cmd(cmdline.begin(), cmdline.end());
  cmd.push_back(L'\0');
  BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(write_pipe);
  if (!ok) {
    CloseHandle(read_pipe);
    return -1;
  }
  // Drain while waiting so a chatty manager cannot deadlock on a full pipe.
  std::string out;
  DWORD waited = 0;
  bool timed_out = false;
  while (true) {
    DWORD avail = 0;
    if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
      char buf[8192];
      DWORD got = 0;
      DWORD want = std::min<DWORD>(avail, sizeof(buf));
      if (ReadFile(read_pipe, buf, want, &got, nullptr) && got > 0)
        out.append(buf, got);
    }
    DWORD w = WaitForSingleObject(pi.hProcess, 50);
    if (w == WAIT_OBJECT_0) break;
    waited += 50;
    if (int(waited) > timeout_ms) {
      TerminateProcess(pi.hProcess, 1);
      timed_out = true;
      break;
    }
    if (out.size() > 8 * 1024 * 1024) break;
  }
  // Final drain.
  char buf[8192];
  DWORD got = 0;
  while (ReadFile(read_pipe, buf, sizeof(buf), &got, nullptr) && got > 0)
    out.append(buf, got);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  CloseHandle(read_pipe);
  if (output) *output = out;
  return timed_out ? -1 : int(code);
}
#else
std::string find_executable(const std::string& name) {
  if (name.find('/') != std::string::npos)
    return access(name.c_str(), X_OK) == 0 ? name : std::string();
  const char* path = getenv("PATH");
  std::vector<std::string> dirs;
  if (path) {
    std::string cur;
    for (const char* s = path;; ++s) {
      if (*s == ':' || *s == '\0') {
        if (!cur.empty()) dirs.push_back(cur);
        cur.clear();
        if (*s == '\0') break;
      } else cur += *s;
    }
  }
  const char* home = getenv("HOME");
  dirs.push_back("/opt/homebrew/bin");
  dirs.push_back("/usr/local/bin");
  dirs.push_back("/usr/bin");
  dirs.push_back("/bin");
  if (home) {
    dirs.push_back(std::string(home) + "/.cargo/bin");
    dirs.push_back(std::string(home) + "/.local/bin");
    dirs.push_back(std::string(home) + "/.dotnet/tools");
    dirs.push_back(std::string(home) + "/.bun/bin");
  }
  for (const auto& d : dirs) {
    std::string cand = d + "/" + name;
    if (access(cand.c_str(), X_OK) == 0) return cand;
  }
  return {};
}

int run_command(const std::vector<std::string>& args, int timeout_ms, std::string* output) {
  if (args.empty()) return -1;
  if (output) output->clear();
  int fds[2];
  if (pipe(fds) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return -1;
  }
  if (pid == 0) {
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[0]);
    close(fds[1]);
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  close(fds[1]);
  std::string out;
  bool timed_out = false;
  int waited = 0;
  int status = 0;
  while (true) {
    fd_set rf;
    FD_ZERO(&rf);
    FD_SET(fds[0], &rf);
    timeval tv{0, 50000};
    int sel = select(fds[0] + 1, &rf, nullptr, nullptr, &tv);
    if (sel > 0 && FD_ISSET(fds[0], &rf)) {
      char buf[8192];
      ssize_t n = read(fds[0], buf, sizeof(buf));
      if (n > 0) out.append(buf, size_t(n));
      else if (n == 0) break;
    }
    pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) {
      // Drain remainder.
      char buf[8192];
      ssize_t n;
      while ((n = read(fds[0], buf, sizeof(buf))) > 0) out.append(buf, size_t(n));
      break;
    }
    waited += 50;
    if (waited > timeout_ms) {
      kill(pid, SIGKILL);
      waitpid(pid, &status, 0);
      timed_out = true;
      break;
    }
    if (out.size() > 8 * 1024 * 1024) {
      kill(pid, SIGKILL);
      waitpid(pid, &status, 0);
      break;
    }
  }
  close(fds[0]);
  if (output) *output = out;
  if (timed_out) return -1;
  if (WIFEXITED(status)) return WEXITSTATUS(status);
  return -1;
}
#endif

} // namespace platform
} // namespace nl
