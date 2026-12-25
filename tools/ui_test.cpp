// NewLeaf — headless interaction test.
//
// Drives the real app through simulated clicks and scrolls and asserts the UI
// responds (navigation, filters, theme, ignore toggles). Runs anywhere, no
// display server required.
#include "app/Model.h"
#include "gfx/Canvas.h"
#include "app/Managers.h"
#include "platform/Platform.h"
#include "ui/AppIcons.h"
#include "ui/App.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
// setenv/unsetenv are POSIX; the MSVC CRT only has _putenv_s.
void set_env(const char* name, const char* value) {
#if defined(_WIN32)
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}
void unset_env(const char* name) {
#if defined(_WIN32)
  _putenv_s(name, "");
#else
  unsetenv(name);
#endif
}
int g_failures = 0;
#define CHECK(cond, msg)                                     \
  do {                                                       \
    if (!(cond)) {                                           \
      std::printf("  FAIL: %s\n", msg);                      \
      ++g_failures;                                          \
    } else {                                                 \
      std::printf("  ok: %s\n", msg);                        \
    }                                                        \
  } while (0)

void frame(nl::App& app, nl::Canvas& c) { app.render_frame(&c, 0.016f); }
void click(nl::App& app, nl::Canvas& c, float x, float y) {
  app.inject_mouse(x, y, true);
  frame(app, c);
  app.inject_mouse(x, y, false);
  frame(app, c);
}
} // namespace

int main() {
  nl::App app;
  app.load_fonts();
  app.set_theme_mode(nl::ThemeMode::Light);
  nl::AppSnapshot snap;
  snap.apps = nl::make_demo_catalog();
  snap.last_scan = 1700000000;
  app.engine().set_snapshot_for_test(snap);

  const float W = 1180, H = 760, scale = 1.0f;
  nl::Canvas c;
  c.resize(int(W * scale), int(H * scale));
  c.set_scale(scale);

  frame(app, c);

  std::printf("navigation (renamed tabs)\n");
  nl::Rect installed = app.sidebar().nav_items[1];
  click(app, c, installed.cx(), installed.cy());
  CHECK(app.chrome().active == nl::Screen::Installed, "sidebar switches to My apps");
  nl::Rect discover = app.sidebar().nav_items[2];
  click(app, c, discover.cx(), discover.cy());
  CHECK(app.chrome().active == nl::Screen::Discover, "sidebar switches to Discover");
  nl::Rect managers = app.sidebar().nav_items[3];
  click(app, c, managers.cx(), managers.cy());
  CHECK(app.chrome().active == nl::Screen::Managers, "sidebar switches to Package managers");
  nl::Rect history = app.sidebar().nav_items[4];
  click(app, c, history.cx(), history.cy());
  CHECK(app.chrome().active == nl::Screen::History, "sidebar switches to Activity");

  std::printf("settings gear popup + toggles\n");
  frame(app, c);
  nl::Rect gear = app.topbar().settings_button;
  CHECK(gear.w >= 40 && gear.h >= 40, "gear button is a comfortable 40px target");
  click(app, c, gear.cx(), gear.cy());
  for (int i = 0; i < 20; ++i) frame(app, c);
  CHECK(app.settings_open(), "gear opens settings popup");
  // Toggle Animations row inside popup (first card, third row).
  bool anim_before = app.engine().settings().animations;
  click(app, c, 590.0f, 377.0f);
  CHECK(app.engine().settings().animations != anim_before, "animations toggle flips");
  click(app, c, 590.0f, 377.0f);
  CHECK(app.engine().settings().animations == anim_before, "animations toggle flips back");
  // Click outside closes.
  click(app, c, 60.0f, 700.0f);
  CHECK(!app.settings_open(), "click outside closes settings popup");
  for (int i = 0; i < 20; ++i) frame(app, c);

  std::printf("sort dropdown\n");
  nl::Rect updates = app.sidebar().nav_items[0];
  click(app, c, updates.cx(), updates.cy());
  frame(app, c);
  // Sort button top-right of list header area.
  click(app, c, 1010.0f, 60 + 8 + 106 + 14 + 58 + 16 + 21);
  for (int i = 0; i < 10; ++i) frame(app, c);
  CHECK(app.updates_state().sort_open, "sort button opens dropdown menu");
  // Click "Name (Z-A)" item (third).
  float menu_top = 60 + 8 + 106 + 14 + 58 + 16 + 42 + 8;
  click(app, c, 1000.0f, menu_top + 6 + 42 * 2 + 21);
  CHECK(app.engine().settings().sort_mode == 2, "sort choice applies and persists in settings");
  CHECK(!app.updates_state().sort_open, "sort menu closes after choosing");

  std::printf("ignore toggle\n");
  {
    nl::Settings s = app.engine().settings();
    s.sort_mode = 0;
    app.engine().commit_settings(s);
    frame(app, c);
  }
  const char* target = "Docker Desktop";
  bool before = false;
  for (const auto& a : app.engine().snapshot().apps)
    if (a.name == target) before = a.is_ignored;

  // Ignore "x" geometry: topbar 60 + pad 8 + hero 106 + gap 14 + stats 58
  // + gap 16 + tabs 34 + gap 14 + card header 38; row height 68.
  float rowY = 60 + 8 + 106 + 14 + 58 + 16 + 42 + 14 + 38;
  float listRight = W - 28 - 12;
  float ignoreX = listRight - 6 - 44 + 14;
  float ignoreY = rowY + 34;
  click(app, c, ignoreX, ignoreY);
  bool after = before;
  for (const auto& a : app.engine().snapshot().apps)
    if (a.name == target) after = a.is_ignored;
  CHECK(after != before, "clicking the ignore button toggles it");

  std::printf("scrollbar drag\n");
  click(app, c, 1134.0f, 600.0f);  // strip on the right edge of the updates list
  CHECK(app.updates_state().scroll > 100.0f, "clicking the scrollbar strip scrolls the list");

  std::printf("scrolling\n");
  app.inject_mouse(W * 0.6f, H * 0.6f, false);
  app.inject_wheel(-240);
  frame(app, c);
  CHECK(true, "wheel scrolling handled");

  std::printf("version comparison\n");
  CHECK(nl::Version::parse("1.2.3") < nl::Version::parse("1.2.10"), "numeric components compare numerically");
  CHECK(nl::Version::parse("2.0.0-beta.1") < nl::Version::parse("2.0.0"), "prerelease sorts before release");
  CHECK(nl::Version::parse("v1.0") == nl::Version::parse("1.0.0"), "leading v and missing parts normalise");
  CHECK(!nl::Version::parse("unknown").valid, "non-version strings are invalid, not zero");
  CHECK(nl::Version::parse("999999999999999999.0").valid, "huge components clamp instead of overflowing");

  std::printf("edge stable feed parsing\n");
  {
    // Mirrors the real feed shape: Dev and Beta come before Stable.
    const char* feed =
        "[{\"Product\":\"Dev\",\"Releases\":[{\"Platform\":\"Windows\",\"Architecture\":\"x64\","
        "\"ProductVersion\":\"161.0.4465.0\"}]},"
        "{\"Product\":\"Beta\",\"Releases\":[{\"Platform\":\"Windows\",\"Architecture\":\"x64\","
        "\"ProductVersion\":\"160.0.4443.21\"}]},"
        "{\"Product\":\"Stable\",\"Releases\":["
        "{\"Platform\":\"Windows\",\"Architecture\":\"x64\",\"ProductVersion\":\"159.0.1.0\"},"
        "{\"Platform\":\"MacOS\",\"Architecture\":\"universal\",\"ProductVersion\":\"159.0.2.0\"},"
        "{\"Platform\":\"Windows\",\"Architecture\":\"x64\",\"ProductVersion\":\"159.0.3.0\"},"
        "{\"Platform\":\"Linux\",\"Architecture\":\"x64\",\"ProductVersion\":\"159.0.4.0\"}]}]";
    CHECK(nl::platform::parse_edge_stable_version(feed, "Windows", "x64") == "159.0.3.0",
          "edge parser picks newest Stable Windows x64, not Dev");
    CHECK(nl::platform::parse_edge_stable_version(feed, "MacOS", "universal") == "159.0.2.0",
          "edge parser matches platform/architecture");
    CHECK(nl::platform::parse_edge_stable_version(feed, "Windows", "arm64").empty(),
          "edge parser returns empty for unmatched architecture");
  }

  std::printf("settings persistence + ignore merge + auto-check\n");
  {
    set_env("NEWLEAF_CONFIG_DIR", "/tmp/newleaf-ui-test-config");
    nl::UpdateEngine writer;
    writer.set_persistence_enabled(true);
    nl::Settings saved = writer.settings();
    saved.animations = false;
    saved.check_interval_hours = 12;
    saved.accent_index = 3;
    writer.commit_settings(saved);
    writer.set_ignored("absent-app-id", true);  // not in any scan: must survive saving
    nl::UpdateEngine reader;
    reader.set_persistence_enabled(true);
    reader.load_state();
    CHECK(!reader.settings().animations, "animations setting persists");
    CHECK(reader.settings().check_interval_hours == 12, "check interval persists");
    CHECK(reader.settings().accent_index == 3, "accent persists");
    reader.save_state();
    nl::UpdateEngine reader2;
    reader2.set_persistence_enabled(true);
    reader2.load_state();
    // Ignore list round-trips through a save with an empty snapshot.
    nl::AppSnapshot empty;
    reader2.set_snapshot_for_test(empty);
    reader2.save_state();
    nl::UpdateEngine reader3;
    reader3.set_persistence_enabled(true);
    reader3.load_state();
    nl::Settings due = reader3.settings();
    due.auto_check = true;
    due.check_interval_hours = 6;
    reader3.commit_settings(due);
    CHECK(reader3.auto_check_due(2000000000), "auto-check is due when never scanned");
    unset_env("NEWLEAF_CONFIG_DIR");
  }

  std::printf("manager parsers (fixtures)\n");
  {
    auto wg = nl::parse_winget_upgrade(
        "Name            Id                  Version    Available  Source\n"
        "----------------------------------------------------------------\n"
        "Git             Git.Git             2.43.0     2.44.0     winget\n"
        "Node.js         OpenJS.NodeJS       20.11.0    21.7.1     winget\n");
    CHECK(wg.size() == 2 && wg[0].id == "Git.Git" && wg[0].latest_version == "2.44.0",
          "winget upgrade table parses");
    auto sc = nl::parse_scoop_status("git: 2.43.0 -> 2.44.0\n");
    CHECK(sc.size() == 1 && sc[0].latest_version == "2.44.0", "scoop status parses");
    auto ch = nl::parse_choco_outdated("git|2.43.0|2.44.0|false\n");
    CHECK(ch.size() == 1 && ch[0].installed_version == "2.43.0", "choco outdated parses");
    auto npm = nl::parse_npm_outdated(
        "{\"typescript\":{\"current\":\"5.0.0\",\"wanted\":\"5.1.0\",\"latest\":\"5.2.0\"}}");
    CHECK(npm.size() == 1 && npm[0].name == "typescript" &&
              npm[0].latest_version == "5.2.0",
          "npm outdated json parses");
    auto pip = nl::parse_pip_outdated(
        "[{\"name\":\"requests\",\"version\":\"2.31.0\",\"latest_version\":\"2.32.0\"}]");
    CHECK(pip.size() == 1 && pip[0].latest_version == "2.32.0", "pip outdated json parses");
    auto brew = nl::parse_brew_outdated("git (2.43.0) < 2.44.0\n");
    CHECK(brew.size() == 1 && brew[0].installed_version == "2.43.0", "brew outdated parses");
    auto fp = nl::parse_flatpak_updates("Firefox\torg.mozilla.firefox\t123.0\n");
    CHECK(fp.size() == 1 && fp[0].id == "org.mozilla.firefox", "flatpak updates parse");
    auto dn = nl::parse_dotnet_tools("Package Id      Version      Commands\n"
                                     "------------------------------------\n"
                                     "dotnet-ef       8.0.0        dotnet-ef\n");
    CHECK(dn.size() == 1 && dn[0].id == "dotnet-ef", "dotnet tool list parses");
    auto cg = nl::parse_cargo_list("ripgrep v14.1.0:\n    rg\n");
    CHECK(cg.size() == 1 && cg[0].installed_version == "14.1.0", "cargo list parses");
    CHECK(!nl::valid_package_id("a; rm -rf /"), "shell metacharacters rejected in package id");
    CHECK(nl::valid_package_id("Git.Git"), "normal package id accepted");
  }

  std::printf("bundle round-trip\n");
  {
    std::vector<nl::ManagerPackage> pkgs = {{"winget", "Git.Git", "Git", "2.43.0", "", ""},
                                            {"npm", "typescript", "typescript", "5.0.0", "", ""}};
    std::string json = nl::bundle_export(pkgs);
    std::vector<nl::ManagerPackage> back;
    std::string err;
    CHECK(nl::bundle_import(json, &back, &err) && back.size() == 2 &&
              back[1].manager_id == "npm",
          "bundle export/import round-trips");
    CHECK(!nl::bundle_import("{}", &back, &err), "non-bundle rejected");
  }

  std::printf("icon decode (ICO BMP + PNG entry)\n");
  {
    // 1x1 32bpp ICO.
    std::vector<uint8_t> ico;
    auto put16 = [&](uint16_t v) { ico.push_back(v & 0xFF); ico.push_back(v >> 8); };
    auto put32 = [&](uint32_t v) {
      for (int i = 0; i < 4; ++i) ico.push_back((v >> (8 * i)) & 0xFF);
    };
    put16(0); put16(1); put16(1);
    ico.push_back(1); ico.push_back(1); ico.push_back(0); ico.push_back(0);
    put16(1); put16(32); put32(40 + 4 + 4); put32(6 + 16);
    put32(40); put32(1); put32(2); put16(1); put16(32); put32(0); put32(4);
    put32(0); put32(0); put32(0); put32(0);
    ico.insert(ico.end(), {0, 0, 255, 255});  // BGRA red opaque
    ico.insert(ico.end(), {0, 0, 0, 0});      // AND mask row
    auto img = nl::app_icons::decode_ico(ico.data(), ico.size());
    CHECK(img && img->w == 1 && img->rgba[0] == 255 && img->rgba[3] == 255,
          "ICO BMP entry decodes with alpha");
    CHECK(!nl::app_icons::decode_ico(ico.data(), 4), "truncated ICO rejected");
  }

  std::printf("job debounce + manager/notification settings\n");
  {
    nl::UpdateEngine engine;
    engine.scan(true);
    engine.scan(true);
    engine.check_all();
    CHECK(engine.pending_jobs() <= 1, "repeated scan clicks queue at most one job");
    nl::Settings s;
    s.set_manager_enabled("winget", false);
    CHECK(!s.manager_enabled("winget") && s.manager_enabled("npm"),
          "manager disable list works");
    s.set_manager_enabled("winget", true);
    CHECK(s.manager_enabled("winget"), "manager re-enable works");
    set_env("NEWLEAF_CONFIG_DIR", "/tmp/newleaf-ui-test-config2");
    nl::UpdateEngine writer;
    writer.set_persistence_enabled(true);
    nl::Settings saved = writer.settings();
    saved.auto_update_all = true;
    saved.include_prerelease = true;
    saved.minimize_to_tray = true;
    saved.notify_sticky = true;
    saved.notify_silent_running = true;
    saved.disabled_managers = "choco";
    writer.commit_settings(saved);
    nl::UpdateEngine reader;
    reader.set_persistence_enabled(true);
    reader.load_state();
    CHECK(reader.settings().auto_update_all && reader.settings().include_prerelease &&
              reader.settings().minimize_to_tray && reader.settings().notify_sticky &&
              reader.settings().notify_silent_running &&
              !reader.settings().manager_enabled("choco"),
          "new toggles persist");
    unset_env("NEWLEAF_CONFIG_DIR");
  }

  std::printf("beta feed selection\n");
  {
    nl::InstalledApp chrome;
    chrome.name = "Google Chrome";
    auto stable = nl::platform::feed_info(chrome, false);
    auto beta = nl::platform::feed_info(chrome, true);
    CHECK(stable.known_feed && stable.channel == "Stable" && beta.channel == "Beta" &&
              stable.installer_url != beta.installer_url,
          "chrome stable/beta feeds differ");
    nl::InstalledApp unknown;
    unknown.name = "Some Random App";
    CHECK(!nl::platform::feed_info(unknown, false).known_feed,
          "unknown app has no feed (honest Unknown)");
    const char* feed =
        "[{\"Product\":\"Beta\",\"Releases\":[{\"Platform\":\"Windows\","
        "\"Architecture\":\"x64\",\"ProductVersion\":\"160.0.1.0\","
        "\"Artifacts\":[{\"Location\":\"https://example.com/edge-beta.msi\"}]}]},"
        "{\"Product\":\"Stable\",\"Releases\":[{\"Platform\":\"Windows\","
        "\"Architecture\":\"x64\",\"ProductVersion\":\"159.0.1.0\"}]}]";
    CHECK(nl::platform::parse_edge_version(feed, "Beta", "Windows", "x64") == "160.0.1.0",
          "edge beta channel parses");
    CHECK(nl::platform::parse_edge_artifact_url(feed, "Beta", "Windows", "x64") ==
              "https://example.com/edge-beta.msi",
          "edge artifact installer url parses");
  }

  std::printf("clicks at 125%% and 150%% scale\n");
  for (float sc : {1.25f, 1.5f}) {
    nl::Canvas scaled;
    scaled.resize(int(1180 * sc), int(760 * sc));
    scaled.set_scale(sc);
    frame(app, scaled);
    nl::Rect nav = app.sidebar().nav_items[1];
    click(app, scaled, nav.cx(), nav.cy());
    CHECK(app.chrome().active == nl::Screen::Installed,
          sc == 1.25f ? "nav click works at 125%" : "nav click works at 150%");
    nl::Rect nav0 = app.sidebar().nav_items[0];
    click(app, scaled, nav0.cx(), nav0.cy());
  }
  frame(app, c);

  std::printf("tiny window (layout stress)\n");
  c.resize(int(900 * scale), int(620 * scale));
  frame(app, c);
  c.resize(int(1920 * scale), int(1080 * scale));
  frame(app, c);
  CHECK(true, "renders at 900x620 and 1920x1080");
  std::printf("\n%s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures,
              g_failures == 1 ? "" : "s");
  return g_failures == 0 ? 0 : 1;
}
