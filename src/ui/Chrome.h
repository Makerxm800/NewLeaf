// NewLeaf — window chrome: the navigation rail, the top bar and shared page
// headers. Kept separate from views so layout math lives in one place.
#pragma once

#include "gfx/Canvas.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <string>
#include <vector>

namespace nl {

// The primary screens.
enum class Screen { Updates, Installed, Discover, Managers, History, Settings };

struct NavItem {
  Screen screen;
  Icon icon;
  std::string label;
  int badge = 0; // count bubble (0 = none)
};

struct ChromeState {
  Screen active = Screen::Updates;
  bool sidebar_collapsed = false;
  int hover_index = -1;
  int hover_top_icon = -1;
  bool search_focused = false;
  bool search_hover = false;
  std::string search_text;
  bool window_maximized = false;
  bool mouse_down = false;
  int hover_win = -1;  // 0 min, 1 max, 2 close
};

// Draws the left rail. Sets layout rects for the nav list so the caller can hit
// test. Returns the screen the user clicked, or `active` if none.
struct SidebarLayout {
  Rect panel;
  Rect logo;
  Rect nav_items[6];
  Rect scan_button;
  Rect footer_settings;
};

SidebarLayout draw_sidebar(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& area,
                           const ChromeState& state, int update_count, int installed_count);

// Top bar (title, search, quick actions, window controls on Windows/macOS).
struct TopBarLayout {
  Rect bar;
  Rect title;
  Rect search;
  Rect refresh_button;   // removed: one check button lives in Overview
  Rect theme_button;
  Rect settings_button;  // small circular gear, opens settings popup
  Rect win_min;
  Rect win_max;
  Rect win_close;
  Rect win_controls;
  bool is_mac = false;
};

TopBarLayout draw_top_bar(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& area,
                          const ChromeState& state, const std::string& title, const std::string& subtitle,
                          bool show_search);

} // namespace nl
