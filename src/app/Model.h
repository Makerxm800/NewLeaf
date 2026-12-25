// NewLeaf — domain model: installed applications, available updates and the
// settings that drive the update engine.
#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace nl {

enum class UpdateState {
  UpToDate,
  UpdateAvailable,
  Downloading,
  Installing,
  Done,
  Failed,
  OpenedExternal,
  Ignored,
  Unknown,
};

enum class AppCategory { Browser, Developer, Media, Productivity, Utility, Security, Communication, Other };

struct Version {
  int major = 0, minor = 0, patch = 0, build = 0;
  std::string prerelease;
  std::string raw;
  bool valid = false;

  static Version parse(const std::string& s);
  bool operator<(const Version& o) const;
  bool operator>(const Version& o) const { return o < *this; }
  bool operator==(const Version& o) const;
  bool operator!=(const Version& o) const { return !(*this == o); }
  bool operator<=(const Version& o) const { return !(*this > o); }
};

struct InstalledApp {
  std::string id;             // stable identifier
  std::string name;
  std::string publisher;
  std::string icon_glyph;     // short 1-2 letter fallback mark
  AppCategory category = AppCategory::Other;
  std::string installed_version;
  std::string latest_version;
  std::string release_notes;
  std::string install_path;
  std::string icon_source;     // DisplayIcon / .icns / theme-icon name or path
  std::string channel;         // "Stable" / "Beta" for the checked feed
  std::string feed_note;       // honest reason when status is Unknown
  std::string source;          // package manager id, empty = system scan
  std::string update_url;      // official download page, when known
  std::string installer_url;   // direct official installer, when known
  bool is_demo = false;        // harness/test data only; never a real scan result
  uint64_t download_size = 0; // bytes for the update payload
  uint64_t installed_size = 0;
  bool is_ignored = false;
  bool is_pinned = false;
  bool auto_update = true;
  time_t last_checked = 0;
  time_t last_updated = 0;
  UpdateState state = UpdateState::UpToDate;
  float progress = 0.0f;      // 0..1 during download/install
  std::string error;

  bool has_update() const {
    return state == UpdateState::UpdateAvailable || state == UpdateState::Downloading ||
           state == UpdateState::Installing || state == UpdateState::Failed;
  }
  bool actionable() const {
    return (state == UpdateState::UpdateAvailable || state == UpdateState::Failed) && !is_ignored;
  }
};

struct HistoryEntry {
  time_t when = 0;
  std::string app_id;
  std::string app_name;
  std::string from_version;
  std::string to_version;
  bool success = true;
  std::string note;
};

struct Settings {
  int theme_mode = 2;          // 0 = Light, 1 = Dark, 2 = System
  int accent_index = 0;        // index into Theme::kAccents
  bool auto_check = true;
  int check_interval_hours = 24;
  bool notifications = true;
  bool auto_update_all = false;
  bool include_prerelease = false;
  bool minimize_to_tray = false;
  bool launch_at_login = false;
  bool animations = true;
  int sort_mode = 0;  // Overview sort: 0 status,1 name A-Z,2 name Z-A,3 version,4 checked
  std::string disabled_managers;  // comma-separated manager ids
  // Notification preferences (all honored by toast + OS notifications).
  bool notify_summary = true;       // summary when a batch finishes
  bool notify_updates = true;       // updates available
  bool notify_silent_running = false;  // silent while an operation runs
  bool notify_failure = true;
  bool notify_success = true;
  bool notify_sticky = false;       // keep update notifications until dismissed
  bool manager_enabled(const std::string& id) const {
    return ("," + disabled_managers + ",").find("," + id + ",") == std::string::npos;
  }
  void set_manager_enabled(const std::string& id, bool on) {
    std::string list = "," + disabled_managers + ",";
    size_t pos = list.find("," + id + ",");
    if (on && pos != std::string::npos) list.erase(pos, id.size() + 1);
    if (!on && pos == std::string::npos) list += id + ",";
    disabled_managers = list.size() > 2 ? list.substr(1, list.size() - 2) : "";
  }

  bool operator==(const Settings& o) const {
    return theme_mode == o.theme_mode && accent_index == o.accent_index &&
           auto_check == o.auto_check && check_interval_hours == o.check_interval_hours &&
           notifications == o.notifications && auto_update_all == o.auto_update_all &&
           include_prerelease == o.include_prerelease && minimize_to_tray == o.minimize_to_tray &&
           launch_at_login == o.launch_at_login && animations == o.animations &&
           sort_mode == o.sort_mode && disabled_managers == o.disabled_managers &&
           notify_summary == o.notify_summary && notify_updates == o.notify_updates &&
           notify_silent_running == o.notify_silent_running &&
           notify_failure == o.notify_failure && notify_success == o.notify_success &&
           notify_sticky == o.notify_sticky;
  }
  bool operator!=(const Settings& o) const { return !(*this == o); }
};

enum class ManagerState { Ready, Disabled, NotFound, Failed, Checking };

struct PackageManager {
  std::string id;           // stable: "winget", "scoop", "npm", ...
  std::string name;         // "WinGet"
  std::string description;  // one line
  std::string docs_url;
  bool enabled = true;
  ManagerState state = ManagerState::Checking;
  std::string version;      // probed version, when found
  std::string path;         // resolved executable path
  std::string error;        // last failure detail
  int package_count = -1;   // -1 = unknown
  time_t last_check = 0;
  bool supports_search = true;
  bool supports_outdated = true;
};

struct ManagerPackage {
  std::string manager_id;
  std::string id;           // package id within the manager
  std::string name;
  std::string installed_version;
  std::string latest_version;
  std::string description;
};

struct AppSnapshot {
  std::vector<InstalledApp> apps;
  std::vector<PackageManager> managers;
  std::vector<ManagerPackage> discover;
  std::string discover_query;
  bool discover_busy = false;
  std::string operation_text;
  bool operation_active = false;
  std::vector<HistoryEntry> history;
  time_t last_scan = 0;
  bool scanning = false;
  bool updating_all = false;
  float scan_progress = 0.0f;
  std::string scan_status;
};

std::vector<InstalledApp> make_demo_catalog();

const char* category_name(AppCategory c);
const char* state_name(UpdateState s);

// Human-readable helpers.
std::string format_bytes(uint64_t bytes);
std::string format_relative_time(time_t when);
std::string format_date(time_t when);
std::string format_time(time_t when);

} // namespace nl
