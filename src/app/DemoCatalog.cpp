// NewLeaf — optional demo catalog.
//
// Used by the platform-independent test harness (and on unsupported platforms)
// so the full UI can be rendered and reviewed without touching a real system.
// The shipping app path lives in Platform.cpp and reads real installed apps.
#include "app/Model.h"

namespace nl {

std::vector<InstalledApp> make_demo_catalog() {
  std::vector<InstalledApp> apps;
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
      {"Google Chrome", "Google LLC", "GC", AppCategory::Browser, "121.0.6167.85", "122.0.6261.94", 118000000},
      {"Visual Studio Code", "Microsoft", "VS", AppCategory::Developer, "1.86.0", "1.87.2", 96000000},
      {"Spotify", "Spotify AB", "SP", AppCategory::Media, "1.2.31", "1.2.33", 74000000},
      {"Git", "Git Project", "GI", AppCategory::Developer, "2.43.0", "2.44.0", 62000000},
      {"Firefox", "Mozilla", "FF", AppCategory::Browser, "122.0", "123.0.1", 143000000},
      {"7-Zip", "Igor Pavlov", "7Z", AppCategory::Utility, "23.01", "24.03", 1600000},
      {"VLC media player", "VideoLAN", "VL", AppCategory::Media, "3.0.20", "3.0.21", 40000000},
      {"Node.js", "OpenJS Foundation", "NJ", AppCategory::Developer, "20.11.0", "21.7.1", 28000000},
      {"Zoom", "Zoom Video", "ZM", AppCategory::Communication, "5.15.7", "5.17.5", 85000000},
      {"Obsidian", "Obsidian", "OB", AppCategory::Productivity, "1.5.3", "1.5.8", 68000000},
      {"OBS Studio", "OBS Project", "OS", AppCategory::Media, "30.0.0", "30.0.2", 132000000},
      {"Notion", "Notion Labs", "NO", AppCategory::Productivity, "3.7.0", "3.8.1", 92000000},
      {"LibreOffice", "The Document Foundation", "LO", AppCategory::Productivity, "7.5.9", "7.6.5", 320000000},
      {"Python 3.12", "Python Software Foundation", "PY", AppCategory::Developer, "3.12.1", "3.12.3", 26000000},
      {"Blender", "Blender Foundation", "BL", AppCategory::Media, "4.0.2", "4.1.1", 290000000},
      {"Slack", "Slack Technologies", "SL", AppCategory::Communication, "4.36.2", "4.38.0", 104000000},
      {"PowerToys", "Microsoft", "PT", AppCategory::Utility, "0.76.0", "0.79.0", 150000000},
      {"Docker Desktop", "Docker Inc.", "DK", AppCategory::Developer, "4.27.0", "4.29.0", 540000000},
      {"Thunderbird", "Mozilla", "TB", AppCategory::Communication, "115.5.0", "115.9.0", 58000000},
      {"Audacity", "Muse Group", "AU", AppCategory::Media, "3.4.0", "3.5.0", 44000000},
  };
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
    a.is_demo = true;
    a.state = UpdateState::UpdateAvailable;
    a.last_checked = 1700000000;
    apps.push_back(a);
  }
  for (auto& a : apps) {
    a.channel = "Stable";
    a.last_checked = 1700000000;
    if (a.name == std::string("Git") || a.name == std::string("Thunderbird") ||
        a.name == std::string("Spotify")) {
      a.latest_version = a.installed_version;
      a.state = UpdateState::UpToDate;
    }
    if (a.name == std::string("7-Zip") || a.name == std::string("Audacity") ||
        a.name == std::string("Blender")) {
      a.state = UpdateState::Unknown;
      a.latest_version.clear();
      a.feed_note = "No official update feed for this app yet";
    }
  }
  // Manager-sourced examples (source badge in the UI).
  for (auto& a : apps) {
    if (a.name == std::string("Node.js")) { a.source = "winget"; a.channel = "WinGet"; }
    if (a.name == std::string("Python 3.12")) { a.source = "winget"; a.channel = "WinGet"; }
    if (a.name == std::string("Docker Desktop")) { a.source = "choco"; a.channel = "Chocolatey"; }
  }
  apps[1].is_ignored = true;
  return apps;
}

} // namespace nl
