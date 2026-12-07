// NewLeaf — platform abstraction.
//
// Windows: reads the registry uninstall keys (HKLM/HKCU, 32/64-bit views).
// macOS:   scans /Applications and ~/Applications bundles for CFBundle versions.
// Other:   returns a small demo catalog so the UI is fully testable anywhere.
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

// Read the newest published version for an app from its update channel.
// Returns an empty string when no upstream is known.
std::string lookup_latest_version(const InstalledApp& app);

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

// A short, stable per-machine id used to seed the demo catalog.
std::string machine_id();

} // namespace platform
} // namespace nl
