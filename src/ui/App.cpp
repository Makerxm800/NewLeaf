#include "ui/App.h"

#include "EmbeddedFonts.h"
#include "core/Log.h"
#include "gfx/Font.h"
#include "platform/Platform.h"

#ifdef NEWLEAF_NO_SDL
#else
#include <SDL.h>
#endif

#include <cmath>
#include <cstring>
#include <thread>

namespace nl {

namespace {
constexpr int kSidebarWidth = 232;
constexpr int kTopBarHeight = 64;

bool rect_hit(const Rect& r, float x, float y) { return r.w > 0 && r.h > 0 && r.contains(x, y); }

} // namespace

App::App() = default;
App::~App() { shutdown(); }

bool App::init() {
  live_ = true;
  load_fonts();

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
    NL_LOGE("SDL_Init failed: %s", SDL_GetError());
    return false;
  }

  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
  SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");

  Uint32 flags = SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE;
  int win_w = logical_w_, win_h = logical_h_;
  window_ = SDL_CreateWindow("NewLeaf", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, win_w, win_h, flags);
  if (!window_) {
    NL_LOGE("CreateWindow failed: %s", SDL_GetError());
    return false;
  }

  // Set a sensible minimum size.
  SDL_SetWindowMinimumSize(window_, 900, 620);

  renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
  if (!renderer_) {
    NL_LOGE("CreateRenderer failed: %s", SDL_GetError());
    return false;
  }

  // Determine DPI scale.
  int draw_w = 0, draw_h = 0;
  SDL_GetRendererOutputSize(renderer_, &draw_w, &draw_h);
  int win_w2 = 0, win_h2 = 0;
  SDL_GetWindowSize(window_, &win_w2, &win_h2);
  scale_ = (win_w2 > 0) ? float(draw_w) / float(win_w2) : 1.0f;
  if (scale_ < 1.0f) scale_ = 1.0f;

  texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, draw_w, draw_h);
  if (!texture_) {
    NL_LOGE("CreateTexture failed: %s", SDL_GetError());
    return false;
  }
  SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_NONE);

  engine_.load_state();
  theme_mode_ = ThemeMode(engine_.settings().theme_mode);
  apply_theme();
  engine_.on_notify = [](const std::string& title, const std::string& body) {
    NL_LOGI("notify: %s - %s", title.c_str(), body.c_str());
  };
  engine_.start();
  engine_.scan(true);

  last_time_ = double(SDL_GetTicks()) / 1000.0;
  NL_LOGI("NewLeaf started (%dx%d @ %.1fx)", draw_w, draw_h, scale_);
  return true;
}

void App::load_fonts() {
  font_regular_.load_weight(FontWeight::Regular, kFontRegular_data, kFontRegularSize);
  font_medium_.load_weight(FontWeight::Medium, kFontMedium_data, kFontMediumSize);
  font_semibold_.load_weight(FontWeight::SemiBold, kFontSemiBold_data, kFontSemiBoldSize);
  font_bold_.load_weight(FontWeight::Bold, kFontBold_data, kFontBoldSize);
  // A single atlas is shared across weights (each face keeps its own glyphs).
  // We simply point every weight at the same object that owns the atlas.
  fonts_.regular = &font_regular_;
  fonts_.medium = &font_regular_;
  fonts_.semibold = &font_regular_;
  fonts_.bold = &font_regular_;
}

void App::apply_theme() {
  theme_ = Theme::from_mode(theme_mode_, platform::system_prefers_dark())
              .with_accent(Theme::accent_for_index(engine_.settings().accent_index));
}

void App::set_theme_mode(ThemeMode mode) {
  theme_mode_ = mode;
  apply_theme();
}

void App::run() {
  bool quit = false;
  while (!quit && !quitting_) {
    double now = double(SDL_GetTicks()) / 1000.0;
    float dt = float(now - last_time_);
    if (dt > 0.1f) dt = 0.1f;
    if (dt <= 0.0f) dt = 0.0001f;
    last_time_ = now;
    anim_clock_ += dt;

    handle_events(&quit);

    engine_.pump();

    // Auto-dismiss toast.
    if (toast_timer_ > 0) {
      toast_timer_ -= dt;
      if (toast_timer_ < 0) toast_timer_ = 0;
    }

    // Render to the framebuffer at device resolution.
    int dw = 0, dh = 0;
    SDL_GetRendererOutputSize(renderer_, &dw, &dh);
    canvas_.resize(dw, dh);
    canvas_.set_scale(scale_);
    render_frame(&canvas_, dt);

    SDL_UpdateTexture(texture_, nullptr, canvas_.pixels(), canvas_.dev_width() * 4);
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
  }

  if (live_) engine_.save_state();
  engine_.stop();
}

void App::shutdown() {
  if (texture_) { SDL_DestroyTexture(texture_); texture_ = nullptr; }
  if (renderer_) { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
  if (window_) { SDL_DestroyWindow(window_); window_ = nullptr; }
  SDL_Quit();
}

void App::layout(const Canvas* view) {
  // Derive logical size from the framebuffer and its UI scale. This keeps the
  // live app and the offline harness in perfect agreement.
  const Canvas& cv = view ? *view : canvas_;
  float s = cv.scale() > 0.0f ? cv.scale() : scale_;
  logical_w_ = int(float(cv.width()) / s);
  logical_h_ = int(float(cv.height()) / s);
  sidebar_rect_ = Rect(0, 0, kSidebarWidth, float(logical_h_));
  topbar_rect_ = Rect(kSidebarWidth, 0, float(logical_w_ - kSidebarWidth), kTopBarHeight);
  content_rect_ = Rect(kSidebarWidth, kTopBarHeight, float(logical_w_ - kSidebarWidth),
                       float(logical_h_ - kTopBarHeight));
}

void App::handle_events(bool* quit) {
  SDL_Event e;
  mouse_clicked_ = false;
  wheel_ = 0;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
      case SDL_QUIT: *quit = true; break;
      case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_CLOSE) *quit = true;
        break;
      case SDL_MOUSEMOTION: {
        int x = e.motion.x, y = e.motion.y;
        mx_ = float(x);
        my_ = float(y);
        break;
      }
      case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT) {
          mx_ = float(e.button.x);
          my_ = float(e.button.y);
          mouse_down_ = true;
          mouse_clicked_ = true;
        }
        break;
      case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) mouse_down_ = false;
        break;
      case SDL_MOUSEWHEEL:
        wheel_ += e.wheel.y * 60.0f;
        break;
      case SDL_KEYDOWN:
        if (e.key.keysym.sym == SDLK_ESCAPE) {
          if (chrome_.search_focused) chrome_.search_focused = false;
          else if (chrome_.search_text.size()) chrome_.search_text.clear();
        } else if (e.key.keysym.sym == SDLK_TAB) {
          static int idx = 0;
          idx = (idx + 1) % 4;
          chrome_.active = Screen(idx);
        } else if (chrome_.search_focused) {
          SDL_Keycode k = e.key.keysym.sym;
          if (k == SDLK_BACKSPACE && !chrome_.search_text.empty()) chrome_.search_text.pop_back();
          else if (k == SDLK_RETURN) chrome_.search_focused = false;
        }
        break;
      case SDL_TEXTINPUT:
        if (chrome_.search_focused) chrome_.search_text += e.text.text;
        break;
    }
  }
  // SDL doesn't always deliver motion before click; keep mx_/my_ current.
}

void App::handle_shell_click() {
  Vec2 m(mx_, my_);
  InputState in;
  in.mouse = m;
  in.clicked = mouse_clicked_;
  in.down = mouse_down_;
  in.wheel = wheel_;
  auto hit = [&](const Rect& r) { return in.clicked && in.hovered(r); };

  // Sidebar navigation.
  for (int i = 0; i < 4; ++i) {
    if (hit(sidebar_layout_.nav_items[i])) {
      chrome_.active = Screen(i);
      chrome_.search_text.clear();
      chrome_.search_focused = false;
      updates_state_.scroll = 0;
      installed_state_.scroll = 0;
      history_state_.scroll = 0;
      settings_state_.scroll = 0;
    }
  }
  if (hit(sidebar_layout_.scan_button)) {
    engine_.scan(true);
    toast_text_ = "Scanning for updates\u2026";
    toast_timer_ = 2.5f;
  }

  // Top bar.
  if (hit(topbar_layout_.theme_button)) {
    set_theme_mode(theme_mode_ == ThemeMode::Dark ? ThemeMode::Light : ThemeMode::Dark);
    engine_.mutable_settings().theme_mode = int(theme_mode_);
    if (live_) engine_.save_state();
  }
  if (hit(topbar_layout_.refresh_button)) {
    engine_.check_all();
    toast_text_ = "Checking all apps\u2026";
    toast_timer_ = 2.5f;
  }
  if (topbar_layout_.search.w > 0 && hit(topbar_layout_.search)) {
    chrome_.search_focused = true;
  } else if (in.clicked && !(topbar_layout_.search.w > 0 && in.hovered(topbar_layout_.search))) {
    chrome_.search_focused = false;
  }

  // Window controls.
  if (hit(topbar_layout_.win_min)) SDL_MinimizeWindow(window_);
  if (hit(topbar_layout_.win_max)) {
    if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(window_);
    else SDL_MaximizeWindow(window_);
  }
  if (hit(topbar_layout_.win_close)) quitting_ = true;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
void App::render_frame(Canvas* c, float dt) {
  layout(c);

  c->clear(theme_.window_bg);

  InputState input;
  input.mouse = Vec2(mx_, my_);
  input.clicked = mouse_clicked_;
  input.down = mouse_down_;
  input.wheel = wheel_;

  // Resolve hover states before drawing (they are consumed during the draw).
  chrome_.hover_index = -1;
  for (int i = 0; i < 4; ++i) {
    if (input.hovered(sidebar_layout_.nav_items[i])) chrome_.hover_index = i;
  }
  chrome_.hover_top_icon = -1;
  if (input.hovered(sidebar_layout_.scan_button)) chrome_.hover_top_icon = 100;
  else if (input.hovered(topbar_layout_.refresh_button)) chrome_.hover_top_icon = 1;
  else if (input.hovered(topbar_layout_.theme_button)) chrome_.hover_top_icon = 2;
  chrome_.hover_win = -1;
  if (!topbar_layout_.is_mac) {
    if (input.hovered(topbar_layout_.win_min)) chrome_.hover_win = 0;
    else if (input.hovered(topbar_layout_.win_max)) chrome_.hover_win = 1;
    else if (input.hovered(topbar_layout_.win_close)) chrome_.hover_win = 2;
  }

  // --- Sidebar ---
  sidebar_layout_ = draw_sidebar(c, fonts_, theme_, sidebar_rect_, chrome_, engine_.update_count(),
                                 int(engine_.snapshot().apps.size()));

  // --- Top bar ---
  std::string title, subtitle;
  bool show_search = true;
  switch (chrome_.active) {
    case Screen::Updates:
      title = "Updates";
      subtitle = "Keep your software fresh, secure and current";
      break;
    case Screen::Installed:
      title = "Installed";
      subtitle = "Everything NewLeaf found on this machine";
      break;
    case Screen::History:
      title = "History";
      subtitle = "A record of every update NewLeaf installed";
      show_search = false;
      break;
    case Screen::Settings:
      title = "Settings";
      subtitle = "Tune how NewLeaf behaves";
      show_search = false;
      break;
  }
  topbar_layout_ = draw_top_bar(c, fonts_, theme_, topbar_rect_, chrome_, title, subtitle, show_search);
  draw_window_controls(c, input);

  // Shell-level hits that don't depend on the view.
  if (input.clicked) handle_shell_click();

  // --- Content ---
  // The active view draws and reports actions; it also reads hover/click from
  // the same pointer state so what you see is exactly what you can click.
  AppSnapshot snap = engine_.snapshot_copy();
  ViewResult result;
  if (chrome_.active == Screen::Updates) {
    result = draw_updates_view(c, fonts_, theme_, content_rect_, snap, updates_state_, chrome_.search_text, dt,
                               input);
  } else if (chrome_.active == Screen::Installed) {
    result = draw_installed_view(c, fonts_, theme_, content_rect_, snap, installed_state_, chrome_.search_text,
                                 dt, input);
  } else if (chrome_.active == Screen::History) {
    result = draw_history_view(c, fonts_, theme_, content_rect_, snap, history_state_, input);
  } else {
    Settings& settings = engine_.mutable_settings();
    Settings before = settings;
    ThemeMode before_mode = theme_mode_;
    result = draw_settings_view(c, fonts_, theme_, content_rect_, settings, theme_mode_, settings_state_, snap,
                                input);
    settings.theme_mode = int(theme_mode_);
    if (memcmp(&before, &settings, sizeof(Settings)) != 0 || before_mode != theme_mode_) {
      if (live_) engine_.save_state();
      apply_theme();
    }
  }

  // Apply view actions.
  switch (result.action) {
    case ViewAction::UpdateAll:
      engine_.update_all();
      toast_text_ = "Updating all apps\u2026";
      toast_timer_ = 3.0f;
      break;
    case ViewAction::Scan:
      engine_.check_all();
      break;
    case ViewAction::UpdateApp: {
      std::string name = result.app_id;
      for (const auto& a : snap.apps) if (a.id == result.app_id) name = a.name;
      engine_.update_app(result.app_id);
      toast_text_ = "Updating " + name + "\u2026";
      toast_timer_ = 2.5f;
      break;
    }
    case ViewAction::IgnoreToggle: {
      bool ignored = false;
      for (const auto& a : snap.apps) if (a.id == result.app_id) ignored = a.is_ignored;
      engine_.set_ignored(result.app_id, !ignored);
      break;
    }
    case ViewAction::ClearHistory:
      engine_.clear_history();
      toast_text_ = "History cleared";
      toast_timer_ = 2.0f;
      break;
    default:
      break;
  }

  draw_toast(c, dt);

  // Consume one-shot input after the whole frame has seen it.
  mouse_clicked_ = false;
  wheel_ = 0.0f;
}

void App::draw_toast(Canvas* c, float dt) {
  (void)dt;
  if (toast_timer_ <= 0.0f || toast_text_.empty()) return;
  float alpha = clampf(toast_timer_ / 0.4f, 0.0f, 1.0f);
  float tw = c->text_width(fonts_.pick(FontWeight::Medium), toast_text_, FontWeight::Medium, type::label);
  Rect box(logical_w_ * 0.5f - (tw + 40) * 0.5f, logical_h_ - 68, tw + 40, 40);
  c->drop_shadow(box, Corners(12), Color::rgba(0x000000, uint8_t(0x40 * alpha)), 0.0f, 16.0f, 0.0f, 6.0f);
  c->fill_round_rect(box, 12, theme_.dark ? Color::rgba(0x1F2D25, uint8_t(0xF0 * alpha))
                                          : Color::rgba(0x16241A, uint8_t(0xF0 * alpha)));
  c->draw_text_centered(fonts_.pick(FontWeight::Medium), toast_text_, box,
                        Color::rgba(0xFFFFFF, uint8_t(0xEC * alpha)), FontWeight::Medium, type::label,
                        TextAlign::Center);
}

void App::draw_window_controls(Canvas* c, InputState& input) {
  if (topbar_layout_.is_mac || topbar_layout_.win_min.w <= 0) return;
  struct Btn { Rect r; int id; };
  Btn btns[3] = {{topbar_layout_.win_min, 0}, {topbar_layout_.win_max, 1}, {topbar_layout_.win_close, 2}};
  for (const auto& b : btns) {
    bool hov = input.hovered(b.r);
    if (hov) {
      Color bg = b.id == 2 ? Color::rgb(0xE5484D) : theme_.surface_hover;
      c->fill_rect(b.r, bg);
    }
    Color fg = (b.id == 2 && hov) ? Color::rgb(0xFFFFFF) : theme_.text_secondary;
    float cx = b.r.cx(), cy = b.r.cy();
    if (b.id == 0) {
      c->fill_rect(Rect(cx - 5, cy - 0.5f, 10, 1.4f), fg);
    } else if (b.id == 1) {
      bool maxed = (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0;
      if (maxed) {
        // Restore glyph: two offset squares.
        c->stroke_round_rect(Rect(cx - 4.5f, cy - 4.5f, 9, 9), 1.5f, 1.2f, fg);
        c->fill_rect(Rect(cx - 2.5f, cy - 6.5f, 7, 1.2f), fg);
      } else {
        c->stroke_round_rect(Rect(cx - 5, cy - 5, 10, 10), 1.5f, 1.2f, fg);
      }
    } else {
      c->draw_line(Vec2(cx - 4.5f, cy - 4.5f), Vec2(cx + 4.5f, cy + 4.5f), 1.4f, fg);
      c->draw_line(Vec2(cx + 4.5f, cy - 4.5f), Vec2(cx - 4.5f, cy + 4.5f), 1.4f, fg);
    }
  }
}

} // namespace nl
