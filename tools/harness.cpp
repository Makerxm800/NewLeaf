// NewLeaf — offline UI harness.
//
// Renders each screen to a PNG with the software renderer. It exercises the
// exact same drawing code as the live app, which makes it invaluable for design
// review and for catching layout regressions without a display server.
//
//   newleaf_harness <out_dir> [dark] [scale] [width] [height] [screen]

#include "app/Model.h"
#include "gfx/Canvas.h"
#include "gfx/Font.h"
#include "app/Managers.h"
#include "ui/App.h"
#include "ui/AppIcons.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

namespace {
void write_png(const char* path, nl::Canvas& c) {
  // Canvas stores RGBA in memory order; stb wants the same, 4 channels.
  stbi_write_png(path, c.dev_width(), c.dev_height(), 4, c.pixels(), c.dev_width() * 4);
  std::printf("wrote %s (%dx%d)\n", path, c.dev_width(), c.dev_height());
}
} // namespace

int main(int argc, char** argv) {
  std::string out_dir = argc > 1 ? argv[1] : ".";
  bool dark = argc > 2 ? std::atoi(argv[2]) != 0 : false;
  float scale = argc > 3 ? float(std::atof(argv[3])) : 2.0f;
  int w = argc > 4 ? std::atoi(argv[4]) : 1180;
  int h = argc > 5 ? std::atoi(argv[5]) : 760;
  std::string only = argc > 6 ? argv[6] : "";

  nl::App app;
  app.load_fonts();
  app.set_live(false);  // never touch the user's real config directory
  app.set_theme_mode(dark ? nl::ThemeMode::Dark : nl::ThemeMode::Light);

  // Populate a realistic snapshot for rendering.
  nl::AppSnapshot snap;
  snap.apps = nl::make_demo_catalog();
  snap.last_scan = std::time(nullptr) - 900;
  for (int i = 0; i < 6; ++i) {
    nl::HistoryEntry e;
    e.when = std::time(nullptr) - 3600 - i * 86400 * 2;
    e.app_name = snap.apps[(i * 3) % snap.apps.size()].name;
    e.from_version = "1." + std::to_string(i) + ".0";
    e.to_version = "1." + std::to_string(i + 1) + ".0";
    e.success = (i != 4);
    snap.history.push_back(e);
  }
  // Sample real-icon rendering + manager/discover demo data.
  for (const auto& a : snap.apps) nl::app_icons::set_sample_icon(a.id, a.name);
  snap.managers = nl::manager_catalog();
  for (size_t i = 0; i < snap.managers.size(); ++i) {
    auto& m = snap.managers[i];
    m.last_check = std::time(nullptr) - 600;
    if (i % 5 == 3) { m.state = nl::ManagerState::NotFound; }
    else if (i % 7 == 5) { m.state = nl::ManagerState::Failed; m.error = "probe timed out"; }
    else if (i % 6 == 4) { m.enabled = false; m.state = nl::ManagerState::Disabled; }
    else {
      m.state = nl::ManagerState::Ready;
      m.version = "1." + std::to_string(i + 2) + ".0";
      m.path = "/usr/bin/" + m.id;
      m.package_count = int(i % 4);
    }
  }
  const char* disc_names[] = {"ripgrep", "fd", "bat", "jq", "fzf", "htop", "neovim", "lazygit"};
  for (int i = 0; i < 8; ++i) {
    nl::ManagerPackage pkg;
    pkg.manager_id = snap.managers[size_t(i) % snap.managers.size()].id;
    pkg.id = pkg.name = disc_names[i];
    pkg.latest_version = "1." + std::to_string(i + 1) + ".0";
    pkg.description = "Fast, friendly command-line tool";
    snap.discover.push_back(pkg);
  }
  snap.discover_query = "tools";
  app.engine().set_snapshot_for_test(snap);  // demo data: harness only, never a real scan

  nl::Canvas canvas;
  canvas.resize(int(w * scale), int(h * scale));
  canvas.set_scale(scale);

  struct Shot { const char* name; nl::Screen screen; };
  Shot shots[] = {{"updates", nl::Screen::Updates},
                  {"installed", nl::Screen::Installed},
                  {"discover", nl::Screen::Discover},
                  {"managers", nl::Screen::Managers},
                  {"history", nl::Screen::History},
                  {"settings", nl::Screen::Settings},
                  {"sort", nl::Screen::Updates},
                  {"notifications", nl::Screen::Settings},
                  {"toast", nl::Screen::Updates}};
  for (const auto& shot : shots) {
    if (!only.empty() && only != shot.name) continue;
    app.open_settings(false);
    app.set_sort_open(false);
    app.set_settings_scroll(0);
    app.set_screen(shot.screen);
    if (std::string(shot.name) == "sort") app.set_sort_open(true);
    if (std::string(shot.name) == "notifications") app.set_settings_scroll(760.0f);
    if (std::string(shot.name) == "toast")
      app.demo_toast("3 updates available — check Overview");
    // The harness forces a theme through the app's public rendering path.
    // Render several frames so layout and animations settle deterministically.
    canvas.clear(nl::Color::rgb(0xFFFFFF));
    for (int f = 0; f < 24; ++f) app.render_frame(&canvas, 0.016f);
    std::string path = out_dir + "/newleaf-" + shot.name + (dark ? "-dark" : "-light") + ".png";
    write_png(path.c_str(), canvas);
  }
  return 0;
}
