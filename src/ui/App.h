// NewLeaf — the application shell.
//
// Owns the SDL window, the framebuffer upload path, input handling, animation
// timing and the UpdateEngine. Each frame it advances animation, drains engine
// events, draws the chrome + active view and presents. Input is handled with an
// immediate-mode model: every frame records hover/click against the regions the
// draw pass produced.
#pragma once

#include "app/UpdateEngine.h"
#include "gfx/Canvas.h"
#include "gfx/Font.h"
#include "ui/Chrome.h"
#include "ui/Views.h"
#include "ui/Widgets.h"

#include <string>
#include <vector>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace nl {

class App {
 public:
  App();
  ~App();

  bool init();
  // Human-readable reason init() returned false (shown to the user, since a
  // GUI-subsystem app has no console for the log line to land in).
  const std::string& last_error() const { return last_error_; }
  // Live apps should not write to user config dirs when run headless.
  void set_live(bool live) { live_ = live; }
  void run();
  void shutdown();

  // Render a single frame to `canvas` at logical size (used by the harness and
  // by the live app). Pure: no SDL required.
  void render_frame(Canvas* canvas, float dt);

  // Exposed for the offline renderer / screenshots.
  UpdateEngine& engine() { return engine_; }
  void set_screen(Screen s) {
    if (s == Screen::Settings) { open_settings(true); return; }
    chrome_.active = s;
    transition_ = 1.0f;
  }
  void open_settings(bool open) {
    settings_open_ = open;
    if (open) settings_state_.scroll = 0;
  }
  bool settings_open() const { return settings_open_; }
  void set_sort_open(bool open) { updates_state_.sort_open = open; }
  void set_settings_scroll(float s) { settings_state_.scroll = s; }
  void demo_toast(const std::string& text) { show_toast(text, 30.0f); }
  void set_theme_mode(ThemeMode mode);
  void apply_theme();
  // Test/automation hooks: inject a pointer position and click without SDL.
  void inject_mouse(float x, float y, bool click) {
    mx_ = x;
    my_ = y;
    mouse_down_ = click;
    if (click) mouse_clicked_ = true;
  }
  void inject_wheel(float dy) { wheel_ += dy; }
  const ChromeState& chrome() const { return chrome_; }
  const SidebarLayout& sidebar() const { return sidebar_layout_; }
  const TopBarLayout& topbar() const { return topbar_layout_; }
  ThemeMode theme_mode() const { return theme_mode_; }
  const UpdateListState& updates_state() const { return updates_state_; }
  void load_fonts();

 private:
  void handle_events(bool* quit);
  void handle_shell_click();
  void layout(const Canvas* c = nullptr);
  void navigate(Screen s);
  void show_toast(const std::string& text, float seconds = 2.5f, bool sticky = false);
  void draw_toast(Canvas* c, float dt);

  std::string last_error_;
  bool sdl_initialized_ = false;
  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  SDL_Texture* texture_ = nullptr;
  Canvas canvas_;
  Font font_regular_, font_medium_, font_semibold_, font_bold_;
  UiFonts fonts_;
  Theme theme_;
  ThemeMode theme_mode_ = ThemeMode::System;
  bool live_ = false;
  UpdateEngine engine_;

  ChromeState chrome_;
  UpdateListState updates_state_;
  InstalledViewState installed_state_;
  HistoryViewState history_state_;
  SettingsViewState settings_state_;
  ManagersViewState managers_state_;
  DiscoverViewState discover_state_;
  std::string discover_query_sent_;
  float discover_debounce_ = 0.0f;
  struct Toast { std::string text; float timer; float total; bool sticky; };
  std::vector<Toast> toasts_;

  Rect sidebar_rect_, topbar_rect_, content_rect_;
  SidebarLayout sidebar_layout_;
  TopBarLayout topbar_layout_;

  float mx_ = 0, my_ = 0;
  bool mouse_down_ = false;
  bool mouse_clicked_ = false;
  float wheel_ = 0;
  float scale_ = 1.0f;
  int logical_w_ = 1180, logical_h_ = 760;

  double last_time_ = 0.0;
  bool settings_open_ = false;
  float settings_anim_ = 0.0f;
  Rect settings_popup_rect_, settings_close_rect_;
  AppSnapshot cached_snap_;
  uint64_t cached_revision_ = ~0ULL;
  int cached_update_count_ = 0;
  bool tray_active_ = false;
  bool hidden_to_tray_ = false;
  float toast_timer_ = 0.0f;
  float toast_total_ = 0.0f;
  float transition_ = 1.0f;
  int texture_w_ = 0, texture_h_ = 0;
  std::string toast_text_;

  // Timing for animated number roll-ups etc.
  float anim_clock_ = 0.0f;
  bool quitting_ = false;
};

} // namespace nl
