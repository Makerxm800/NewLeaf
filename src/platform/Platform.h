// NewLeaf — platform abstraction.
//
// Windows: reads the registry uninstall keys (HKLM/HKCU, 32/64-bit views).
// macOS:   scans /Applications and ~/Applications bundles for CFBundle versions.
// Linux:   scans .desktop entries. Demo data is never merged into real scans.
#pragma once

#include "app/Model.h"

#include <string>
#include <vector>

namespace nl {
namespace platform {

enum class OS { Windows, macOS, Linux, Unknown };
OS os();
std::string os_name();

// Enumerate installed applications. May be slow; call off the UI thread.
std::vector<InstalledApp> enumerate_installed_apps();

struct UpdateInfo {
  std::string latest_version;
  std::string download_url;  // official vendor download page
};

// Read the newest published version from a known official feed. Empty fields
// mean NewLeaf does not know — callers must show "unknown", not "up to date".
UpdateInfo lookup_update(const InstalledApp& app);
std::string lookup_latest_version(const InstalledApp& app);

// Extract the newest Stable-channel version for a platform/architecture from
// Microsoft's Edge products feed. The feed lists Dev/Beta first, so taking the
// first ProductVersion in the document would report a prerelease as stable.
// Exposed for tests.
std::string parse_edge_stable_version(const std::string& json, const std::string& platform_name,
                                      const std::string& arch);

// Best-effort desktop notification. Returns false when the platform has no
// usable notification mechanism; the app still shows its in-app toast.
bool notify(const std::string& title, const std::string& body);

// Register/remove launch-at-login for the current executable.
bool set_launch_at_login(bool enabled);
std::string executable_path();

// Where settings/history are persisted ("%APPDATA%/NewLeaf", "~/Library/...")
std::string config_dir();
std::string data_dir();

bool file_exists(const std::string& path);
bool read_file(const std::string& path, std::string* out);
bool write_file(const std::string& path, const std::string& contents);

// Launch a downloaded installer / shell command detached from the UI.
bool launch_installer(const std::string& path);
bool open_path(const std::string& path);
bool open_url(const std::string& url);

// True if the OS is currently in a dark appearance.
bool system_prefers_dark();
bool system_accent_available();

// Number of logical CPU cores, used to size the worker pool.
int cpu_count();

// A short, stable per-machine id (diagnostics only).
std::string machine_id();

} // namespace platform
} // namespace nl
