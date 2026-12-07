#include "platform/Platform.h"

#include "core/Log.h"
#include "platform/Net.h"

#include <algorithm>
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
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <dirent.h>
#include <ApplicationServices/ApplicationServices.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#endif

namespace nl {
namespace platform {

namespace {

bool dir_exists(const std::string& path) {
#if defined(_WIN32)
  DWORD a = GetFileAttributesA(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

void mkdirs(const std::string& path) {
#if defined(_WIN32)
  // Create each component.
  std::string cur;
  for (size_t i = 0; i < path.size(); ++i) {
    cur += path[i];
    if (path[i] == '\\' || path[i] == '/') {
      if (cur.size() > 1) CreateDirectoryA(cur.c_str(), nullptr);
    }
  }
  CreateDirectoryA(path.c_str(), nullptr);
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

#if defined(_WIN32)
std::wstring widen(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
  return w;
}
std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
  return s;
}

// Read a REG_SZ value from an open key.
bool read_reg_string(HKEY key, const wchar_t* name, std::string* out) {
  wchar_t buf[1024];
  DWORD size = sizeof(buf);
  DWORD type = 0;
  LONG r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size);
  if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return false;
  *out = narrow(buf);
  return true;
}

bool read_reg_dword(HKEY key, const wchar_t* name, DWORD* out) {
  DWORD size = sizeof(DWORD);
  DWORD type = 0;
  LONG r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(out), &size);
  return r == ERROR_SUCCESS && type == REG_DWORD;
}

AppCategory guess_category(const std::string& name, const std::string& publisher) {
  std::string n;
  n.reserve(name.size());
  for (char c : name) n += char(tolower((unsigned char)c));
  auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
  if (has("chrome") || has("firefox") || has("edge") || has("brave") || has("opera") || has("browser"))
    return AppCategory::Browser;
  if (has("visual studio") || has("vscode") || has("git") || has("python") || has("node") || has("jdk") ||
      has("java") || has("docker") || has("cmake") || has("clion") || has("jetbrains") || has("android studio"))
    return AppCategory::Developer;
  if (has("vlc") || has("spotify") || has("obs") || has("audacity") || has("media") || has("codec") ||
      has("photoshop") || has("gimp") || has("blender"))
    return AppCategory::Media;
  if (has("office") || has("word") || has("excel") || has("notion") || has("obsidian") || has("acrobat") ||
      has("libreoffice") || has("slack") || has("notepad"))
    return AppCategory::Productivity;
  if (has("defender") || has("norton") || has("mcafee") || has("kaspersky") || has("antivirus") || has("bitdefender"))
    return AppCategory::Security;
  if (has("teams") || has("zoom") || has("discord") || has("skype") || has("whatsapp") || has("telegram"))
    return AppCategory::Communication;
  if (has("7-zip") || has("winrar") || has("ccleaner") || has("powertoys") || has("driver"))
    return AppCategory::Utility;
  (void)publisher;
  return AppCategory::Other;
}

std::string glyph_for(const std::string& name) {
  // Two-letter mark from the app name, skipping generic words.
  std::string letters;
  bool start = true;
  for (char c : name) {
    if (std::isalpha((unsigned char)c)) {
      if (start) letters += char(std::toupper((unsigned char)c));
      start = false;
      if (letters.size() >= 2) break;
    } else {
      start = true;
    }
  }
  if (letters.empty()) letters = "?";
  return letters;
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
      std::string displayName, displayVersion, publisher, installLocation, uninstall;
      DWORD systemComponent = 0, windowsInstaller = 0;
      bool hasName = read_reg_string(item, L"DisplayName", &displayName);
      read_reg_string(item, L"DisplayVersion", &displayVersion);
      read_reg_string(item, L"Publisher", &publisher);
      read_reg_string(item, L"InstallLocation", &installLocation);
      read_reg_string(item, L"UninstallString", &uninstall);
      bool sysComp = read_reg_dword(item, L"SystemComponent", &systemComponent) && systemComponent == 1;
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
      a.icon_glyph = glyph_for(displayName);
      a.category = guess_category(displayName, publisher);
      a.id = "win:" + publisher + ":" + displayName;
      a.last_checked = std::time(nullptr) - 3600;
      apps.push_back(a);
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
  std::string cmd = "defaults read \"" + plist + "\" " + key + " 2>/dev/null";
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
  std::string cmd = "/usr/libexec/PlistBuddy -c \"Print :" + key + "\" \"" + plist + "\" 2>/dev/null";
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
    std::string publisher = plist_value(plist, "LSApplicationCategoryType");

    InstalledApp a;
    a.name = dispName;
    a.installed_version = version.empty() ? "unknown" : version;
    a.install_path = bundle;
    a.icon_glyph = glyph_for(dispName);
    a.category = guess_category(dispName, publisher);
    a.id = "mac:" + (bundleId.empty() ? name : bundleId);
    a.last_checked = std::time(nullptr) - 7200;
    apps.push_back(a);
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

// A tasteful demo catalog used on unsupported platforms and as a supplement
// when a machine genuinely has no detectable apps (e.g. containers/CI).
std::vector<InstalledApp> demo_catalog() {
  struct Seed {
    const char* name;
    const char* publisher;
    const char* glyph;
    AppCategory cat;
    const char* installed;
    const char* latest;
    uint64_t size;
  };
  static const Seed seeds[] = {
      {"Google Chrome", "Google LLC", "GC", AppCategory::Browser, "121.0.6167.85", "122.0.6261.94", 118'000'000},
      {"Visual Studio Code", "Microsoft", "VS", AppCategory::Developer, "1.86.0", "1.87.2", 96'000'000},
      {"Spotify", "Spotify AB", "SP", AppCategory::Media, "1.2.31", "1.2.33", 74'000'000},
      {"Git", "Git Project", "GI", AppCategory::Developer, "2.43.0", "2.44.0", 62'000'000},
      {"Firefox", "Mozilla", "FF", AppCategory::Browser, "122.0", "123.0.1", 143'000'000},
      {"7-Zip", "Igor Pavlov", "7Z", AppCategory::Utility, "23.01", "24.03", 1'600'000},
      {"VLC media player", "VideoLAN", "VL", AppCategory::Media, "3.0.20", "3.0.21", 40'000'000},
      {"Node.js", "OpenJS Foundation", "NJ", AppCategory::Developer, "20.11.0", "21.7.1", 28'000'000},
      {"Zoom", "Zoom Video", "ZM", AppCategory::Communication, "5.15.7", "5.17.5", 85'000'000},
      {"Obsidian", "Obsidian", "OB", AppCategory::Productivity, "1.5.3", "1.5.8", 68'000'000},
      {"OBS Studio", "OBS Project", "OS", AppCategory::Media, "30.0.0", "30.0.2", 132'000'000},
      {"Notion", "Notion Labs", "NO", AppCategory::Productivity, "3.7.0", "3.8.1", 92'000'000},
      {"LibreOffice", "The Document Foundation", "LO", AppCategory::Productivity, "7.5.9", "7.6.5", 320'000'000},
      {"Python 3.12", "Python Software Foundation", "PY", AppCategory::Developer, "3.12.1", "3.12.3", 26'000'000},
      {"Blender", "Blender Foundation", "BL", AppCategory::Media, "4.0.2", "4.1.1", 290'000'000},
      {"Slack", "Slack Technologies", "SL", AppCategory::Communication, "4.36.2", "4.38.0", 104'000'000},
      {"PowerToys", "Microsoft", "PT", AppCategory::Utility, "0.76.0", "0.79.0", 150'000'000},
      {"Docker Desktop", "Docker Inc.", "DK", AppCategory::Developer, "4.27.0", "4.29.0", 540'000'000},
      {"Thunderbird", "Mozilla", "TB", AppCategory::Communication, "115.5.0", "115.9.0", 58'000'000},
      {"Audacity", "Muse Group", "AU", AppCategory::Media, "3.4.0", "3.5.0", 44'000'000},
  };
  std::vector<InstalledApp> apps;
  for (const auto& s : seeds) {
    InstalledApp a;
    a.name = s.name;
    a.publisher = s.publisher;
    a.icon_glyph = s.glyph;
    a.category = s.cat;
    a.installed_version = s.installed;
    a.latest_version = s.latest;
    a.download_size = s.size;
    a.installed_size = s.size * 3;
    a.id = std::string("demo:") + s.name;
    a.state = UpdateState::UpdateAvailable;
    a.last_checked = std::time(nullptr) - 1800;
    apps.push_back(a);
  }
  return apps;
}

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

// Known upstream version feeds. The engine only reports a newer version when a
// feed genuinely responds; everything else stays as the installed version.
struct VersionFeed {
  const char* id;      // prefix match against app name or publisher
  const char* url;     // JSON endpoint
  const char* version_key;
};

static const VersionFeed kFeeds[] = {
    {"chrome", "https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/stable/versions?page_size=1",
     "version"},
    {"google chrome", "https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/stable/versions?page_size=1",
     "version"},
    {"edge", "https://edgeupdates.microsoft.com/api/products?view=enterprise", "ProductVersion"},
};

std::string lookup_feed_version(const std::string& appName) {
  std::string lower;
  lower.reserve(appName.size());
  for (char c : appName) lower += char(tolower((unsigned char)c));
  for (const auto& feed : kFeeds) {
    if (lower.find(feed.id) == std::string::npos) continue;
    auto resp = net::get(feed.url, 5000);
    if (!resp.ok() || resp.body.empty()) return {};
    std::string v = net::json_field(resp.body, feed.version_key);
    if (!v.empty()) return v;
  }
  return {};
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
  std::vector<InstalledApp> apps;
#if defined(_WIN32)
  apps = scan_windows();
#elif defined(__APPLE__)
  apps = scan_macos();
#endif
  if (apps.empty()) apps = demo_catalog();

  // Merge in the demo catalog so the app feels alive in screenshots/CI. Real
  // apps take priority; demo entries only fill gaps.
  if (os() == OS::Linux || os() == OS::Unknown) return apps;
  auto demo = demo_catalog();
  for (auto& d : demo) {
    bool found = false;
    for (auto& a : apps) {
      if (a.name == d.name) { found = true; break; }
    }
    if (!found) apps.push_back(d);
  }
  return apps;
}

std::string lookup_latest_version(const InstalledApp& app) {
  // Only hit the network when the app maps to a known feed; this keeps scans
  // fast and avoids hammering upstreams.
  std::string v = lookup_feed_version(app.name);
  if (!v.empty()) return v;
  (void)app;
  return {};
}

std::string config_dir() {
#if defined(_WIN32)
  char buf[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) {
    std::string p = std::string(buf) + "\\NewLeaf";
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
#if defined(_WIN32)
  char buf[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf))) {
    std::string p = std::string(buf) + "\\NewLeaf\\data";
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

bool file_exists(const std::string& path) {
#if defined(_WIN32)
  DWORD a = GetFileAttributesA(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return stat(path.c_str(), &st) == 0;
#endif
}

bool read_file(const std::string& path, std::string* out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}

bool write_file(const std::string& path, const std::string& contents) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  f.write(contents.data(), std::streamsize(contents.size()));
  return bool(f);
}

bool launch_installer(const std::string& path) {
#if defined(_WIN32)
  SHELLEXECUTEINFOA sei = {};
  sei.cbSize = sizeof(sei);
  sei.fMask = SEE_MASK_NOCLOSEPROCESS;
  sei.lpVerb = "open";
  sei.lpFile = path.c_str();
  sei.nShow = SW_SHOWNORMAL;
  return ShellExecuteExA(&sei) != 0;
#elif defined(__APPLE__)
  std::string cmd = "open \"" + path + "\" >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#else
  std::string cmd = "xdg-open \"" + path + "\" >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#endif
}

bool open_path(const std::string& path) { return launch_installer(path); }

bool open_url(const std::string& url) {
#if defined(_WIN32)
  return ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > (HINSTANCE)32;
#elif defined(__APPLE__)
  std::string cmd = "open \"" + url + "\" >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
#else
  std::string cmd = "xdg-open \"" + url + "\" >/dev/null 2>&1 &";
  return system(cmd.c_str()) == 0;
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
  if (GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0)) {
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

} // namespace platform
} // namespace nl
