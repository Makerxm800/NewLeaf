#include "ui/Chrome.h"

#include "gfx/Font.h"

#include <cmath>

namespace nl {

namespace {

void draw_nav_row(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& row, Icon icon,
                  const std::string& label, int badge, bool active, bool hover) {
  float r = radius::lg;
  if (hover && !active) c->fill_round_rect(row, r, t.surface_hover.with_alpha(0.75f));
  (void)active;  // active pill is drawn once, animated, by draw_sidebar

  Color fg = active ? t.accent_text : t.text_secondary;
  float iconSize = 19.0f;
  Rect ib(row.x + 12, row.cy() - iconSize * 0.5f, iconSize, iconSize);
  draw_icon(c, icon, ib, fg, 1.75f);

  Rect tb(row.x + 12 + iconSize + 12, row.y, row.w - iconSize - 60, row.h);
  c->draw_text_centered(fonts.pick(active ? FontWeight::SemiBold : FontWeight::Medium), label, tb, fg,
                        active ? FontWeight::SemiBold : FontWeight::Medium, type::body, TextAlign::Left);

  if (badge > 0) {
    std::string s = badge > 99 ? "99+" : std::to_string(badge);
    float tw = c->text_width(fonts.pick(FontWeight::Bold), s, FontWeight::Bold, type::micro);
    Rect bb(row.right() - tw - 26, row.cy() - 10, tw + 16, 20);
    c->fill_round_rect(bb, 10, t.accent);
    c->draw_text_centered(fonts.pick(FontWeight::Bold), s, bb, t.text_on_accent, FontWeight::Bold, type::micro,
                          TextAlign::Center);
  }
}

} // namespace

SidebarLayout draw_sidebar(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& area,
                           const ChromeState& state, int update_count, int installed_count) {
  SidebarLayout L;
  L.panel = area;
  c->fill_rect(area, t.sidebar_bg);
  // Right hairline.
  c->fill_rect(Rect(area.right() - 1, area.y, 1, area.h), t.hairline);

  float pad = 14.0f;
  float x = area.x + pad;
  float w = area.w - pad * 2;

  // Logo + wordmark.
  L.logo = Rect(x, area.y + 18, w, 40);
  Rect mark(L.logo.x, L.logo.y + 4, 32, 32);
  draw_logo(c, mark, t.accent, t.text_on_accent.a ? Color(255, 255, 255) : Color(255, 255, 255));
  c->draw_text_centered(fonts.pick(FontWeight::Bold), "NewLeaf", Rect(mark.right() + 10, L.logo.y, w - 50, L.logo.h),
                        t.text_primary, FontWeight::Bold, 18.0f, TextAlign::Left);

  // A "Beta" pill next to the wordmark would be fussy; instead a version chip at the bottom.

  NavItem items[4] = {
      {Screen::Updates, Icon::Download, "Updates", update_count},
      {Screen::Installed, Icon::Package, "Installed", 0},
      {Screen::History, Icon::History, "History", 0},
      {Screen::Settings, Icon::Settings, "Settings", 0},
  };
  (void)installed_count;

  float y = L.logo.bottom() + 22;
  for (int i = 0; i < 4; ++i) L.nav_items[i] = Rect(x, y + i * 46, w, 42);
  {
    // One gliding selection pill behind the active row.
    static Anim nav_pos;
    float target = float(state.active);
    if (!nav_pos.initialized) {
      nav_pos.t = target;
      nav_pos.initialized = true;
    }
    nav_pos.target = target;
    // tick() clamps to 0..1, so advance the continuous position manually.
    if (!animations_enabled()) nav_pos.t = target;
    else nav_pos.t += (target - nav_pos.t) * (1.0f - std::exp(-14.0f * animation_dt()));
    if (std::fabs(target - nav_pos.t) < 0.001f) nav_pos.t = target;
    Rect pill(x, y + nav_pos.t * 46.0f, w, 42);
    c->fill_round_rect(pill, radius::lg, t.accent_soft);
    c->fill_round_rect(Rect(pill.x + 2, pill.y + pill.h * 0.30f, 3.0f, pill.h * 0.40f), 2.0f, t.accent);
  }
  for (int i = 0; i < 4; ++i) {
    draw_nav_row(c, fonts, t, L.nav_items[i], items[i].icon, items[i].label, items[i].badge,
                 state.active == items[i].screen, state.hover_index == i);
    y += 46;
  }

  // Footer: scan button + status.
  float footerH = 96;
  float fy = area.bottom() - footerH - 8;
  L.scan_button = Rect(x, fy, w, 40);
  bool hoverScan = state.hover_top_icon == 100;
  draw_button(c, fonts, t, L.scan_button, "Scan for updates", ButtonStyle::Secondary, hoverScan, hoverScan && state.mouse_down, Icon::Refresh,
              true, true, radius::lg);

  L.footer_settings = Rect(x, fy + 46, w, 34);
  // A subtle environment chip: OS name + app version.
  Rect env(L.footer_settings.x, L.footer_settings.y + 2, w, 30);
  c->fill_round_rect(env, 8, t.dark ? Color::rgba(0xFFFFFF, 0x08) : Color::rgba(0x1E3A24, 0x06));
  draw_icon(c, Icon::Monitor, Rect(env.x + 9, env.cy() - 7, 14, 14), t.text_tertiary, 1.6f);
  c->draw_text_centered(fonts.pick(FontWeight::Medium), "v" NL_VERSION, Rect(env.x + 30, env.y, env.w - 36, env.h),
                        t.text_tertiary, FontWeight::Medium, type::micro, TextAlign::Left);

  return L;
}

TopBarLayout draw_top_bar(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& area,
                          const ChromeState& state, const std::string& title, const std::string& subtitle,
                          bool show_search) {
  TopBarLayout L;
  L.bar = area;
  c->fill_rect(Rect(area.x, area.y, area.w, area.h), t.window_bg);
  c->fill_rect(Rect(area.x, area.bottom() - 1, area.w, 1), t.hairline);

  float x = area.x + 28;
  L.title = Rect(x, area.y + 12, 360, area.h - 20);

#if defined(__APPLE__)
  L.is_mac = true;
#endif

  // Right-aligned controls. Reserve room for the window buttons first so the
  // search field and quick actions never collide with them.
  float controlsReserve = 0.0f;  // native window frame owns min/max/close
  float right = area.right() - 20 - controlsReserve;
  if (L.is_mac) right -= 8; // traffic lights handle themselves
  L.refresh_button = Rect(right - 36, area.cy() - 17, 34, 34);
  right = L.refresh_button.x - 6;
  L.theme_button = Rect(right - 36, area.cy() - 17, 34, 34);
  right = L.theme_button.x - 14;

  if (show_search) {
    float sw = 260;
    L.search = Rect(right - sw, area.cy() - 18, sw, 36);
    right = L.search.x - 12;
  } else {
    L.search = Rect(right, area.cy() - 18, 0, 0);
  }

  // Title block, laid out against whatever space the controls leave us. The
  // search field shrinks and then disappears as the window narrows, so the
  // title never collides with it.
  float titleRight = (show_search && L.search.w > 0 ? L.search.x : L.theme_button.x) - 20;
  float titleWidth = std::max(120.0f, titleRight - x);
  if (show_search && titleWidth < 300.0f) {
    // Give the title more room by shrinking the search field proportionally.
    float shrink = std::min(L.search.w - 120.0f, 300.0f - titleWidth);
    if (shrink > 0) {
      L.search.x += shrink;
      L.search.w -= shrink;
      titleRight += shrink;
      titleWidth += shrink;
    } else {
      L.search.w = 0;
    }
  }
  c->draw_text_centered(fonts.pick(FontWeight::Bold), title, Rect(x, area.y + 10, titleWidth, 26),
                        t.text_primary, FontWeight::Bold, type::title, TextAlign::Left);
  if (!subtitle.empty() && titleWidth > 300.0f) {
    c->draw_text_centered(fonts.pick(FontWeight::Regular), subtitle, Rect(x, area.y + 34, titleWidth, 20),
                          t.text_secondary, FontWeight::Regular, type::caption, TextAlign::Left);
  }

  if (show_search) {
    draw_search_field(c, fonts, t, L.search, state.search_text, state.search_focused, state.search_hover,
                      !state.search_text.empty());
  }
  draw_icon_button(c, t, L.refresh_button, Icon::Refresh, state.hover_top_icon == 1, false);
  draw_icon_button(c, t, L.theme_button, t.dark ? Icon::Sun : Icon::Moon, state.hover_top_icon == 2, false);

  // Native frame provides window controls on every platform; drawing a
  // second custom set inside the client area looked broken and had no drag
  // region. Layout rects stay empty so hit-testing ignores them.
  L.win_min = L.win_max = L.win_close = L.win_controls = Rect();
  return L;
}

} // namespace nl
