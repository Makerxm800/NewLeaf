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
#include <ctime>
#include <thread>

namespace nl {

namespace {
constexpr int kSidebarWidth = 216;
constexpr int kTopBarHeight = 60;

} // namespace

App::App() = default;
App::~App() { shutdown(); }

bool App::init() {
  live_ = true;
  last_error_.clear();
  auto fail = [this](const std::string& what) {
    const char* sdl_err = SDL_GetError();
    last_error_ = what;
    if (sdl_err && *sdl_err) last_error_ += std::string(": ") + sdl_err;
    NL_LOGE("%s", last_error_.c_str());
    return false;
  };

  // Embedded fonts do not need SDL; a failure here is not fatal (the UI
  // falls back between weights), but never let it throw out of startup.
  try {
    load_fonts();
  } catch (const std::exception& e) {
    NL_LOGW("Font loading failed, continuing: %s", e.what());
  } catch (...) {
    NL_LOGW("Font loading failed, continuing");
  }

  // Hints must be set BEFORE SDL_Init: the DPI-awareness hint is read while
  // the video driver starts, and setting it afterwards (as v1.0.0 did) is a
  // no-op that can leave the window blurry/mis-scaled. The macOS hint must
  // NOT be "1": that makes NewLeaf a background app with no Dock icon and a
  // window the user may never see.
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
  SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "0");
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
    // One retry without TIMER/events extras: a broken audio/timer subsystem
    // should not stop a software updater from opening.
    SDL_ClearError();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return fail("Could not start the display system (SDL)");
  }
  sdl_initialized_ = true;

  Uint32 flags = SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN;
  window_ = SDL_CreateWindow("NewLeaf", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             logical_w_, logical_h_, flags);
  if (!window_) {
    // Retry plain: some drivers reject ALLOW_HIGHDPI/RESIZABLE combos.
    SDL_ClearError();
    window_ = SDL_CreateWindow("NewLeaf", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               logical_w_, logical_h_, SDL_WINDOW_SHOWN);
  }
  if (!window_) return fail("Could not create the NewLeaf window");
  SDL_SetWindowMinimumSize(window_, 900, 620);
  SDL_ShowWindow(window_);
  SDL_RaiseWindow(window_);

  // Renderer fallbacks, best first. The framebuffer is software-rendered by
  // us either way, so a software SDL renderer is fully correct — it must be
  // reached on machines with broken/old GPU drivers instead of exiting.
  const Uint32 renderer_attempts[] = {
      SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC,
      SDL_RENDERER_ACCELERATED,
      SDL_RENDERER_SOFTWARE,
      0,
  };
  for (Uint32 attempt : renderer_attempts) {
    SDL_ClearError();
    renderer_ = SDL_CreateRenderer(window_, -1, attempt);
    if (renderer_) break;
  }
  if (!renderer_) return fail("Could not create a renderer for the NewLeaf window");

  int draw_w = 0, draw_h = 0;
  SDL_GetRendererOutputSize(renderer_, &draw_w, &draw_h);
  int win_w = 0, win_h = 0;
  SDL_GetWindowSize(window_, &win_w, &win_h);
  // A 0x0 report (minimized at launch, odd driver) used to make texture
  // creation fail and the app exit silently. Fall back to logical size;
  // run() recreates the texture when a real size arrives.
  if (draw_w <= 0) draw_w = win_w > 0 ? win_w : logical_w_;
  if (draw_h <= 0) draw_h = win_h > 0 ? win_h : logical_h_;
  scale_ = (win_w > 0) ? float(draw_w) / float(win_w) : 1.0f;
  if (!(scale_ >= 1.0f) || scale_ > 4.0f) scale_ = 1.0f;  // also catches NaN

  texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888,
                               SDL_TEXTUREACCESS_STREAMING, draw_w, draw_h);
  if (!texture_) {
    // Try the other common byte order before giving up.
    SDL_ClearError();
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888,
                                 SDL_TEXTUREACCESS_STREAMING, draw_w, draw_h);
  }
  if (!texture_) return fail("Could not create the drawing surface");
  texture_w_ = draw_w;
  texture_h_ = draw_h;
  SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_NONE);

  // State/engine problems (corrupt settings, unwritable config dir, a bad
  // registry entry, no network) must degrade, never stop the window opening.
  try {
    engine_.set_persistence_enabled(live_);
    engine_.load_state();
  } catch (const std::exception& e) {
    NL_LOGW("Could not load saved state, starting fresh: %s", e.what());
  } catch (...) {
    NL_LOGW("Could not load saved state, starting fresh");
  }
  {
    int mode = engine_.settings().theme_mode;
    theme_mode_ = ThemeMode(mode < 0 ? 0 : (mode > 2 ? 2 : mode));
  }
  try {
    apply_theme();
  } catch (...) {
    theme_ = Theme::from_mode(theme_mode_, false);
  }
  engine_.on_notify = [this](const std::string& title, const std::string& body) {
    Settings s = engine_.settings();
    if (!s.notifications) return;
    bool failure = body.find("fail") != std::string::npos ||
                   body.find("could not") != std::string::npos ||
                   body.find("Could not") != std::string::npos;
    bool updates = body.find("update") != std::string::npos &&
                   body.find("available") != std::string::npos;
    if (failure && !s.notify_failure) return;
    if (updates && !s.notify_updates) return;
    if (!failure && !updates && !s.notify_success && !s.notify_summary) return;
    bool silent = s.notify_silent_running && engine_.is_busy();
    show_toast(body, 4.0f, s.notify_sticky && updates);
    if (!silent) {
      try { platform::notify(title, body); } catch (...) {}
    }
  };
  updates_state_.sort_mode = engine_.settings().sort_mode;
  if (engine_.settings().minimize_to_tray && platform::tray_supported())
    tray_active_ = platform::tray_show();
  SDL_StartTextInput();
  try {
    engine_.start();
    engine_.probe_managers();
    if (engine_.auto_check_due(std::time(nullptr))) engine_.scan(true);
  } catch (const std::exception& e) {
    NL_LOGW("Update engine failed to start, UI continues: %s", e.what());
  } catch (...) {
    NL_LOGW("Update engine failed to start, UI continues");
  }

  last_time_ = double(SDL_GetTicks()) / 1000.0;
  NL_LOGI("NewLeaf started (%dx%d @ %.1fx)", draw_w, draw_h, scale_);
  return true;
}

void App::load_fonts() {
  font_regular_.load_weight(FontWeight::Regular, kFontRegular_data, kFontRegularSize);
  font_medium_.load_weight(FontWeight::Medium, kFontMedium_data, kFontMediumSize);
  font_semibold_.load_weight(FontWeight::SemiBold, kFontSemiBold_data, kFontSemiBoldSize);
  font_bold_.load_weight(FontWeight::Bold, kFontBold_data, kFontBoldSize);
  // Each weight has its own embedded face; use them all so the type
  // hierarchy is real rather than regular text everywhere.
  fonts_.regular = &font_regular_;
  fonts_.medium = &font_medium_;
  fonts_.semibold = &font_semibold_;
  fonts_.bold = &font_bold_;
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

    double frame_start = double(SDL_GetTicks()) / 1000.0;
    handle_events(&quit);

    // System tray actions (Windows).
    if (platform::tray_supported()) {
      switch (platform::tray_poll()) {
        case platform::TrayAction::Restore:
          SDL_ShowWindow(window_);
          SDL_RestoreWindow(window_);
          SDL_RaiseWindow(window_);
          hidden_to_tray_ = false;
          break;
        case platform::TrayAction::Check:
          SDL_ShowWindow(window_);
          SDL_RestoreWindow(window_);
          SDL_RaiseWindow(window_);
          hidden_to_tray_ = false;
          engine_.scan(true);
          break;
        case platform::TrayAction::Quit:
          quit = true;
          break;
        default:
          break;
      }
    }

    engine_.pump();
    if (!engine_.is_busy() && engine_.auto_check_due(std::time(nullptr))) engine_.check_all();


    // Render to the framebuffer at device resolution.
    int dw = 0, dh = 0;
    SDL_GetRendererOutputSize(renderer_, &dw, &dh);
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    if (dw <= 0 || dh <= 0) {
      // Minimized / not yet sized: wait for a real size instead of exiting
      // (v1.0.0 broke out of the loop here and the app vanished).
      SDL_Delay(16);
      continue;
    }
    if (win_w > 0) scale_ = std::min(4.0f, std::max(1.0f, float(dw) / float(win_w)));
    if (dw != texture_w_ || dh != texture_h_ || !texture_) {
      // The streaming texture is fixed-size: recreate it on resize or the
      // image stretches and the upload can write out of bounds.
      if (texture_) SDL_DestroyTexture(texture_);
      texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888,
                                   SDL_TEXTUREACCESS_STREAMING, dw, dh);
      if (texture_) {
        SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_NONE);
        texture_w_ = dw;
        texture_h_ = dh;
      }
    }
    if (!texture_) {
      // Transient driver failure: keep the app alive and retry next frame.
      SDL_Delay(50);
      continue;
    }
    canvas_.resize(dw, dh);
    canvas_.set_scale(scale_);
    render_frame(&canvas_, dt);

    SDL_UpdateTexture(texture_, nullptr, canvas_.pixels(), canvas_.dev_width() * 4);
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);

    // Frame cap: without vsync the software renderer would spin at 100% CPU
    // and starve input on low-end machines (felt as click glitches).
    double frame_ms = (double(SDL_GetTicks()) / 1000.0 - frame_start) * 1000.0;
    if (frame_ms < 15.0) SDL_Delay(Uint32(15.0 - frame_ms));
  }
  platform::tray_hide();

  try { engine_.save_state(); } catch (...) {}
  try { engine_.stop(); } catch (...) {}
}

void App::shutdown() {
  if (texture_) { SDL_DestroyTexture(texture_); texture_ = nullptr; }
  if (renderer_) { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
  if (window_) { SDL_DestroyWindow(window_); window_ = nullptr; }
  // The harness/test construct App without init(); only quit SDL if we
  // actually started it.
  if (sdl_initialized_) {
    SDL_Quit();
    sdl_initialized_ = false;
  }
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
        if (e.window.event == SDL_WINDOWEVENT_CLOSE) {
          if (engine_.settings().minimize_to_tray && platform::tray_supported() &&
              platform::tray_show()) {
            SDL_HideWindow(window_);
            hidden_to_tray_ = true;
            tray_active_ = true;
          } else {
            *quit = true;
          }
        } else if (e.window.event == SDL_WINDOWEVENT_MINIMIZED) {
          if (engine_.settings().minimize_to_tray && platform::tray_supported() &&
              platform::tray_show()) {
            SDL_HideWindow(window_);
            hidden_to_tray_ = true;
            tray_active_ = true;
          }
        }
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
      case SDL_MOUSEWHEEL: {
        float amount = e.wheel.preciseY != 0.0f ? e.wheel.preciseY : float(e.wheel.y);
        if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) amount = -amount;
        wheel_ += amount * 48.0f;
        break;
      }
      case SDL_KEYDOWN:
        if (e.key.keysym.sym == SDLK_ESCAPE) {
          if (settings_open_) settings_open_ = false;
          else if (updates_state_.sort_open) updates_state_.sort_open = false;
          else if (chrome_.search_focused) chrome_.search_focused = false;
          else if (chrome_.search_text.size()) chrome_.search_text.clear();
        } else if (e.key.keysym.sym == SDLK_TAB) {
          int idx = (int(chrome_.active) + 1) % 5;
          navigate(Screen(idx));
        } else if ((e.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) && e.key.keysym.sym == SDLK_f) {
          chrome_.search_focused = true;
        } else if (settings_open_ && settings_state_.search_focused) {
          SDL_Keycode k = e.key.keysym.sym;
          if (k == SDLK_BACKSPACE && !settings_state_.query.empty()) {
            size_t n = settings_state_.query.size();
            size_t i = n - 1;
            while (i > 0 && (uint8_t(settings_state_.query[i]) & 0xC0) == 0x80) --i;
            settings_state_.query.erase(i);
            settings_state_.scroll = 0;
          } else if (k == SDLK_RETURN) settings_state_.search_focused = false;
        } else if (chrome_.search_focused) {
          SDL_Keycode k = e.key.keysym.sym;
          if (k == SDLK_BACKSPACE && !chrome_.search_text.empty()) {
            // Erase one UTF-8 code point, not one byte.
            size_t n = chrome_.search_text.size();
            size_t i = n - 1;
            while (i > 0 && (uint8_t(chrome_.search_text[i]) & 0xC0) == 0x80) --i;
            chrome_.search_text.erase(i);
          } else if (k == SDLK_RETURN) chrome_.search_focused = false;
        }
        break;
      case SDL_TEXTINPUT:
        if (settings_open_ && settings_state_.search_focused) {
          settings_state_.query += e.text.text;
          settings_state_.scroll = 0;
        } else if (chrome_.search_focused) chrome_.search_text += e.text.text;
        break;
    }
  }
  // SDL doesn't always deliver motion before click; keep mx_/my_ current.
}

void App::navigate(Screen s) {
  if (s == Screen::Settings) { open_settings(true); return; }
  settings_open_ = false;
  updates_state_.sort_open = false;
  if (s == Screen::Managers) engine_.probe_managers();
  if (chrome_.active != s) transition_ = 0.0f;
  chrome_.active = s;
  chrome_.search_text.clear();
  chrome_.search_focused = false;
  updates_state_.scroll = 0;
  installed_state_.scroll = 0;
  history_state_.scroll = 0;
  settings_state_.scroll = 0;
}

void App::show_toast(const std::string& text, float seconds, bool sticky) {
  for (auto& toast : toasts_)
    if (toast.text == text) { toast.timer = seconds; return; }
  toasts_.push_back({text, seconds, seconds, sticky});
  while (toasts_.size() > 3) toasts_.erase(toasts_.begin());
}

void App::handle_shell_click() {
  Vec2 m(mx_, my_);
  InputState in;
  in.mouse = m;
  in.clicked = mouse_clicked_;
  in.down = mouse_down_;
  in.wheel = wheel_;
  auto hit = [&](const Rect& r) { return in.clicked && in.hovered(r); };

  if (settings_open_) return;  // popup is modal; handled in render_frame

  for (int i = 0; i < 5; ++i) {
    if (hit(sidebar_layout_.nav_items[i])) navigate(Screen(i));
  }
  if (hit(topbar_layout_.settings_button)) {
    open_settings(true);
    return;
  }
  if (hit(topbar_layout_.theme_button)) {
    set_theme_mode(theme_mode_ == ThemeMode::Dark ? ThemeMode::Light : ThemeMode::Dark);
    Settings next = engine_.settings();
    next.theme_mode = int(theme_mode_);
    engine_.commit_settings(next);
  }
  if (topbar_layout_.search.w > 0 && hit(topbar_layout_.search)) {
    chrome_.search_focused = true;
  } else if (in.clicked && !(topbar_layout_.search.w > 0 && in.hovered(topbar_layout_.search))) {
    chrome_.search_focused = false;
  }
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
void App::render_frame(Canvas* c, float dt) {
  layout(c);
  Settings current_settings = engine_.settings();
  anim_clock_ += dt;
  set_animation_context(dt, current_settings.animations, anim_clock_);
  if (transition_ < 1.0f) {
    transition_ = current_settings.animations
                      ? std::min(1.0f, transition_ + dt / 0.26f)
                      : 1.0f;
  }
  // Settings popup animation (scale+fade via inset + scrim alpha).
  {
    float target = settings_open_ ? 1.0f : 0.0f;
    if (!current_settings.animations) settings_anim_ = target;
    else settings_anim_ += (target - settings_anim_) * std::min(1.0f, dt * 12.0f);
    if (std::fabs(target - settings_anim_) < 0.005f) settings_anim_ = target;
  }
  chrome_.mouse_down = mouse_down_;

  // Cached snapshot: copying 79 apps (strings and all) twice per frame was
  // pure waste. Refresh only when the engine revision moves.
  if (engine_.revision() != cached_revision_) {
    cached_revision_ = engine_.revision();
    cached_snap_ = engine_.snapshot();
    cached_update_count_ = 0;
    for (const auto& a : cached_snap_.apps)
      if (a.actionable()) ++cached_update_count_;
  }
  const AppSnapshot& snap = cached_snap_;

  c->clear(theme_.window_bg);

  InputState input;
  input.mouse = Vec2(mx_, my_);
  input.clicked = mouse_clicked_;
  input.down = mouse_down_;
  input.wheel = wheel_;
  bool popup_visible = settings_open_ || settings_anim_ > 0.01f;
  InputState view_input = input;
  if (popup_visible) {  // modal: underlying view gets no clicks/wheel
    view_input.clicked = false;
    view_input.wheel = 0;
  }

  chrome_.hover_index = -1;
  for (int i = 0; i < 5; ++i) {
    if (input.hovered(sidebar_layout_.nav_items[i])) chrome_.hover_index = i;
  }
  chrome_.hover_top_icon = -1;
  if (input.hovered(topbar_layout_.settings_button)) chrome_.hover_top_icon = 3;
  else if (input.hovered(topbar_layout_.theme_button)) chrome_.hover_top_icon = 2;
  chrome_.hover_win = -1;
  chrome_.search_hover = input.hovered(topbar_layout_.search);

  sidebar_layout_ = draw_sidebar(c, fonts_, theme_, sidebar_rect_, chrome_, cached_update_count_,
                                 int(snap.apps.size()));

  std::string title, subtitle;
  bool show_search = true;
  switch (chrome_.active) {
    case Screen::Updates:
      title = "Overview";
      subtitle = "Updates for your apps, checked against official sources";
      break;
    case Screen::Installed:
      title = "My apps";
      subtitle = "Everything NewLeaf found on this machine";
      break;
    case Screen::Discover:
      title = "Discover";
      subtitle = "Search packages across your package managers";
      break;
    case Screen::Managers:
      title = "Package managers";
      subtitle = "Sources NewLeaf checks for updates";
      show_search = false;
      break;
    case Screen::History:
      title = "Activity";
      subtitle = "Downloads opened, installs launched, and failures";
      show_search = false;
      break;
    case Screen::Settings:
      title = "Overview";
      subtitle = "Updates for your apps, checked against official sources";
      break;
  }
  topbar_layout_ = draw_top_bar(c, fonts_, theme_, topbar_rect_, chrome_, title, subtitle,
                                show_search);

  if (input.clicked && !popup_visible) handle_shell_click();

  // Content with a gentle slide+fade on screen change.
  float slide = current_settings.animations ? (1.0f - ease::out_cubic(transition_)) * 16.0f : 0.0f;
  Rect content = content_rect_.offset(slide, 0);
  updates_state_.sort_mode = current_settings.sort_mode;
  ViewResult result;
  if (chrome_.active == Screen::Managers) {
    result = draw_managers_view(c, fonts_, theme_, content, snap, managers_state_, view_input);
  } else if (chrome_.active == Screen::Discover) {
    // Debounced search: fire 350ms after typing stops.
    if (chrome_.search_text != discover_query_sent_) {
      discover_debounce_ += dt;
      if (discover_debounce_ > 0.35f) {
        discover_query_sent_ = chrome_.search_text;
        discover_debounce_ = 0.0f;
        if (!chrome_.search_text.empty()) engine_.discover_search(chrome_.search_text);
      }
    } else {
      discover_debounce_ = 0.0f;
    }
    result = draw_discover_view(c, fonts_, theme_, content, snap, discover_state_,
                                chrome_.search_text, view_input);
  } else if (chrome_.active == Screen::Installed) {
    result = draw_installed_view(c, fonts_, theme_, content, snap, installed_state_,
                                 chrome_.search_text, dt, view_input);
  } else if (chrome_.active == Screen::History) {
    result = draw_history_view(c, fonts_, theme_, content, snap, history_state_, view_input);
  } else {
    result = draw_updates_view(c, fonts_, theme_, content, snap, updates_state_,
                               chrome_.search_text, dt, view_input);
  }
  if (updates_state_.sort_changed) {
    updates_state_.sort_changed = false;
    Settings next = engine_.settings();
    next.sort_mode = updates_state_.sort_mode;
    engine_.commit_settings(next);
  }
  if (transition_ < 1.0f && current_settings.animations) {
    Color veil = theme_.window_bg.with_alpha((1.0f - ease::out_cubic(transition_)) * 0.55f);
    c->fill_rect(content_rect_, veil);
  }

  // --- Settings popup ------------------------------------------------------
  ViewResult settings_result;
  if (popup_visible) {
    float e = ease::out_cubic(settings_anim_);
    c->fill_rect(Rect(0, 0, float(logical_w_), float(logical_h_)),
                 theme_.overlay.with_alpha(e * 0.5f));
    float pw = std::min(680.0f, logical_w_ - 48.0f);
    float ph = std::min(640.0f, logical_h_ - 48.0f);
    Rect popup((logical_w_ - pw) * 0.5f, (logical_h_ - ph) * 0.5f + (1.0f - e) * 14.0f, pw, ph);
    float inset = (1.0f - e) * 10.0f;
    popup = popup.inset(inset, inset * 0.7f);
    settings_popup_rect_ = popup;
    c->drop_shadow(popup, Corners(radius::xxl), Color::rgba(0x000000, 0x55), 0.0f, 34.0f, 0.0f,
                   14.0f);
    c->fill_round_rect(popup, radius::xxl, theme_.surface_raised);
    c->stroke_round_rect(popup.inset(0.5f), radius::xxl, 1.0f, theme_.hairline_strong);

    // Header: gear mark + title + close X (44px target).
    Rect gear(popup.x + 22, popup.y + 18, 40, 40);
    c->fill_circle(gear.cx(), gear.cy(), 20, theme_.accent_soft);
    draw_icon(c, Icon::Settings, gear.inset(9), theme_.accent_text, 1.8f);
    c->draw_text_centered(fonts_.pick(FontWeight::Bold), "Settings",
                          Rect(gear.right() + 14, popup.y + 16, 240, 26), theme_.text_primary,
                          FontWeight::Bold, type::title, TextAlign::Left);
    c->draw_text_centered(fonts_.pick(FontWeight::Regular), "Tune how NewLeaf behaves",
                          Rect(gear.right() + 14, popup.y + 42, 300, 18), theme_.text_secondary,
                          FontWeight::Regular, type::caption, TextAlign::Left);
    settings_close_rect_ = Rect(popup.right() - 58, popup.y + 14, 44, 44);
    bool close_hover = input.hovered(settings_close_rect_);
    if (close_hover)
      c->fill_circle(settings_close_rect_.cx(), settings_close_rect_.cy(), 19,
                     theme_.surface_hover);
    draw_icon(c, Icon::X, settings_close_rect_.inset(13),
              close_hover ? theme_.text_primary : theme_.text_secondary, 2.0f);
    c->fill_rect(Rect(popup.x + 22, popup.y + 72, popup.w - 44, 1), theme_.hairline);

    Rect body(popup.x + 6, popup.y + 80, popup.w - 12, popup.h - 92);
    Settings settings = engine_.settings();
    Settings before = settings;
    ThemeMode before_mode = theme_mode_;
    InputState sinput = input;
    if (!settings_open_) { sinput.clicked = false; sinput.wheel = 0; }
    settings_result = draw_settings_view(c, fonts_, theme_, body, settings, theme_mode_,
                                         settings_state_, snap, sinput);
    settings.theme_mode = int(theme_mode_);
    if (settings != before || before_mode != theme_mode_) {
      if (settings.launch_at_login != before.launch_at_login &&
          !platform::set_launch_at_login(settings.launch_at_login)) {
        settings.launch_at_login = before.launch_at_login;
        show_toast("Could not change launch at login on this system");
      }
      if (settings.minimize_to_tray != before.minimize_to_tray) {
        if (settings.minimize_to_tray && platform::tray_supported()) {
          if (platform::tray_show()) {
            tray_active_ = true;
            show_toast("Tray icon on — minimize or close sends NewLeaf there");
          } else {
            settings.minimize_to_tray = before.minimize_to_tray;
            show_toast("Could not create the tray icon");
          }
        } else if (!settings.minimize_to_tray && platform::tray_supported()) {
          platform::tray_hide();
          tray_active_ = false;
        } else if (settings.minimize_to_tray) {
          show_toast("Minimize will tuck NewLeaf out of the way");
        }
      }
      bool auto_turned_on = settings.auto_update_all && !before.auto_update_all;
      bool prerelease_changed = settings.include_prerelease != before.include_prerelease;
      engine_.commit_settings(settings);
      apply_theme();
      if (auto_turned_on && cached_update_count_ > 0) {
        engine_.update_all();
        show_toast("Installing available updates from official installers…", 3.0f);
      }
      if (prerelease_changed) {
        engine_.scan(true);
        show_toast(settings.include_prerelease ? "Checking Beta channels…"
                                               : "Checking Stable channels…");
      }
    }
    // Close: X button or click outside the popup.
    if (settings_open_ && input.clicked &&
        (input.hovered(settings_close_rect_) || !input.hovered(popup))) {
      settings_open_ = false;
    }
  }

  // Apply view actions. Shell work goes to the engine worker (never blocks UI).
  auto apply_action = [&](const ViewResult& r) {
    switch (r.action) {
      case ViewAction::UpdateAll:
        engine_.update_all();
        show_toast(engine_.settings().auto_update_all
                       ? "Downloading official installers…"
                       : "Opening official download pages…",
                   3.0f);
        break;
      case ViewAction::Scan:
        engine_.scan(true);
        show_toast("Checking for updates…");
        break;
      case ViewAction::UpdateApp: {
        std::string name = r.app_id;
        for (const auto& a : snap.apps) if (a.id == r.app_id) name = a.name;
        engine_.update_app(r.app_id);
        show_toast(engine_.settings().auto_update_all
                       ? "Downloading the official installer for " + name + "…"
                       : "Opening the official download for " + name + "…");
        break;
      }
      case ViewAction::IgnoreToggle: {
        bool ignored = false;
        for (const auto& a : snap.apps) if (a.id == r.app_id) ignored = a.is_ignored;
        engine_.set_ignored(r.app_id, !ignored);
        show_toast(ignored ? "App restored" : "App ignored", 1.8f);
        break;
      }
      case ViewAction::ClearHistory:
        engine_.clear_history();
        show_toast("Activity cleared", 2.0f);
        break;
      case ViewAction::OpenApp: {
        for (const auto& a : snap.apps) {
          if (a.id != r.app_id) continue;
          if (a.install_path.empty())
            show_toast("Install location is not available for " + a.name);
          else
            engine_.open_external(a.install_path, false);
          break;
        }
        break;
      }
      case ViewAction::OpenReleaseNotes:
        engine_.open_external("https://github.com/Makerxm800/NewLeaf/releases", true);
        break;
      case ViewAction::OpenDataFolder:
        engine_.open_external(platform::config_dir(), false);
        break;
      case ViewAction::ToggleManager: {
        Settings next = engine_.settings();
        next.set_manager_enabled(r.app_id, !next.manager_enabled(r.app_id));
        engine_.commit_settings(next);
        engine_.probe_managers();
        show_toast(next.manager_enabled(r.app_id) ? "Manager enabled" : "Manager disabled",
                   1.8f);
        break;
      }
      case ViewAction::CheckManager:
        engine_.check_manager(r.app_id);
        show_toast("Checking that manager…");
        break;
      case ViewAction::ManagerDocs:
        engine_.open_external(r.app_id, true);
        break;
      case ViewAction::InstallPackage: {
        size_t nl = r.app_id.find('\n');
        engine_.install_package(r.app_id.substr(0, nl),
                                nl == std::string::npos ? "" : r.app_id.substr(nl + 1),
                                r.extra);
        show_toast("Installing " + r.extra + "…", 3.0f);
        break;
      }
      case ViewAction::ExportBundle:
        engine_.export_bundle();
        show_toast("Exporting bundle…");
        break;
      case ViewAction::ImportBundle:
        engine_.import_bundle();
        show_toast("Importing bundle…", 3.0f);
        break;
      case ViewAction::OpenManagers:
        settings_open_ = false;
        navigate(Screen::Managers);
        break;
      case ViewAction::Navigate:
        navigate(r.navigate_to);
        break;
      default:
        break;
    }
  };
  apply_action(result);
  apply_action(settings_result);

  // Tooltips for icon-only controls.
  if (!popup_visible && chrome_.hover_top_icon == 3)
    draw_tooltip(c, fonts_, theme_,
                 Vec2(topbar_layout_.settings_button.x - 30,
                      topbar_layout_.settings_button.bottom() + 8),
                 "Settings");
  else if (!popup_visible && chrome_.hover_top_icon == 2)
    draw_tooltip(c, fonts_, theme_,
                 Vec2(topbar_layout_.theme_button.x - 34,
                      topbar_layout_.theme_button.bottom() + 8),
                 theme_.dark ? "Light theme" : "Dark theme");

#ifndef NEWLEAF_NO_SDL
  // Pointer cursor over anything clickable (live app only; harness has no SDL
  // window but SDL itself is linked, so guard on window_).
  if (window_) {
    bool clickable = chrome_.hover_index >= 0 || chrome_.hover_top_icon >= 0 ||
                     chrome_.search_hover ||
                     (popup_visible && input.hovered(settings_popup_rect_));
    static SDL_Cursor* hand = nullptr;
    static SDL_Cursor* arrow = nullptr;
    if (!hand) {
      hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
      arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    }
    SDL_SetCursor(clickable && hand ? hand : arrow);
  }
#endif

  if (snap.operation_active && !snap.operation_text.empty()) {
    Rect bar(28, logical_h_ - 76, std::min(460.0f, logical_w_ - 280.0f), 52);
    c->drop_shadow(bar, Corners(14), theme_.shadow, 0.0f, 18.0f, 0.0f, 6.0f);
    c->fill_round_rect(bar, 14, theme_.surface_raised);
    c->stroke_round_rect(bar.inset(0.5f), 14, 1.0f, theme_.hairline_strong);
    float spin = anim_clock_ * 5.0f;
    c->fill_ring(bar.x + 28, bar.cy(), 10, 2.4f, theme_.accent_soft);
    c->fill_circle(bar.x + 28 + std::cos(spin) * 10, bar.cy() + std::sin(spin) * 10, 3,
                   theme_.accent);
    c->draw_text_centered(fonts_.pick(FontWeight::Medium), snap.operation_text,
                          Rect(bar.x + 50, bar.y, bar.w - 150, bar.h), theme_.text_primary,
                          FontWeight::Medium, type::label, TextAlign::Left);
    Rect cancel(bar.right() - 92, bar.cy() - 18, 80, 36);
    draw_button(c, fonts_, theme_, cancel, "Cancel", ButtonStyle::Ghost,
                input.hovered(cancel), input.hovered(cancel) && input.down, Icon::X, true, true,
                radius::lg);
    if (input.clicked && input.hovered(cancel)) {
      engine_.cancel_operation();
      show_toast("Cancelling after the current step…");
    }
  }
  draw_toast(c, dt);

  mouse_clicked_ = false;
  wheel_ = 0.0f;
}

void App::draw_toast(Canvas* c, float dt) {
  // Stacked toasts, newest at the bottom; click dismisses. Sticky toasts
  // (notify_sticky) stay until clicked.
  float y = logical_h_ - 24.0f;
  for (int i = int(toasts_.size()) - 1; i >= 0; --i) {
    Toast& toast = toasts_[size_t(i)];
    if (!toast.sticky) toast.timer -= dt;
    if (toast.timer <= 0.0f && !toast.sticky) {
      toasts_.erase(toasts_.begin() + i);
      continue;
    }
    float elapsed = toast.total - toast.timer;
    float in = clampf(elapsed / 0.25f, 0.0f, 1.0f);
    float out = toast.sticky ? 1.0f : clampf(toast.timer / 0.35f, 0.0f, 1.0f);
    float alpha = std::min(ease::out_cubic(in), out);
    float tw = c->text_width(fonts_.pick(FontWeight::Medium), toast.text, FontWeight::Medium,
                             type::label);
    tw = std::min(tw, logical_w_ - 160.0f);
    Rect box(logical_w_ * 0.5f - (tw + 64) * 0.5f, y - 44 + (1.0f - alpha) * 10.0f, tw + 64, 44);
    c->drop_shadow(box, Corners(12), Color::rgba(0x000000, uint8_t(0x40 * alpha)), 0.0f, 16.0f,
                   0.0f, 6.0f);
    c->fill_round_rect(box, 12, theme_.dark ? Color::rgba(0x2E3D33, uint8_t(0xF5 * alpha))
                                            : Color::rgba(0x16241A, uint8_t(0xF2 * alpha)));
    c->stroke_round_rect(box.inset(0.5f), 12, 1.4f,
                         theme_.accent.with_alpha(0.75f * alpha));
    draw_icon(c, Icon::Bell, Rect(box.x + 14, box.cy() - 8, 16, 16),
              theme_.accent_text.with_alpha(alpha), 2.0f);
    c->draw_text_centered(fonts_.pick(FontWeight::Medium), toast.text,
                          Rect(box.x + 38, box.y, tw + 4, box.h),
                          Color::rgba(0xFFFFFF, uint8_t(0xEC * alpha)), FontWeight::Medium,
                          type::label, TextAlign::Left);
    Rect xbtn(box.right() - 36, box.cy() - 14, 28, 28);
    draw_icon(c, Icon::X, xbtn.inset(7), Color::rgba(0xFFFFFF, uint8_t(0xE6 * alpha)), 2.0f);
    if (mouse_clicked_ && Rect(mx_, my_, 1, 1).intersect(box).w > 0) {
      toasts_.erase(toasts_.begin() + i);
      mouse_clicked_ = false;
      continue;
    }
    y = box.y - 10;
  }
}

} // namespace nl
