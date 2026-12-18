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
  std::string update_url;      // official download page, when known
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
  bool minimize_to_tray = false;  // reserved; tray icon is not implemented yet
  bool launch_at_login = false;
  bool animations = true;

  bool operator==(const Settings& o) const {
    return theme_mode == o.theme_mode && accent_index == o.accent_index &&
           auto_check == o.auto_check && check_interval_hours == o.check_interval_hours &&
           notifications == o.notifications && auto_update_all == o.auto_update_all &&
           include_prerelease == o.include_prerelease && minimize_to_tray == o.minimize_to_tray &&
           launch_at_login == o.launch_at_login && animations == o.animations;
  }
  bool operator!=(const Settings& o) const { return !(*this == o); }
};

struct AppSnapshot {
  std::vector<InstalledApp> apps;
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
