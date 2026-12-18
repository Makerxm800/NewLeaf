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
#include "ui/App.h"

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
  app.engine().set_snapshot_for_test(snap);  // demo data: harness only, never a real scan

  nl::Canvas canvas;
  canvas.resize(int(w * scale), int(h * scale));
  canvas.set_scale(scale);

  nl::Screen screens[] = {nl::Screen::Updates, nl::Screen::Installed, nl::Screen::History, nl::Screen::Settings};
  const char* names[] = {"updates", "installed", "history", "settings"};

  for (int i = 0; i < 4; ++i) {
    if (!only.empty() && only != names[i]) continue;
    app.set_screen(screens[i]);
    // The harness forces a theme through the app's public rendering path.
    // Render several frames so layout and animations settle deterministically.
    canvas.clear(nl::Color::rgb(0xFFFFFF));
    for (int f = 0; f < 24; ++f) app.render_frame(&canvas, 0.016f);
    std::string path = out_dir + "/newleaf-" + names[i] + (dark ? "-dark" : "-light") + ".png";
    write_png(path.c_str(), canvas);
  }
  return 0;
}
