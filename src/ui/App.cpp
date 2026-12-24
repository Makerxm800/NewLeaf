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
    show_toast(body, 3.5f);
    if (engine_.settings().notifications) {
      try { platform::notify(title, body); } catch (...) {}
    }
  };
  SDL_StartTextInput();
  try {
    engine_.start();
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

    handle_events(&quit);

    engine_.pump();
    if (!engine_.is_busy() && engine_.auto_check_due(std::time(nullptr))) engine_.check_all();

    // Auto-dismiss toast.
    if (toast_timer_ > 0) {
      toast_timer_ -= dt;
      if (toast_timer_ < 0) toast_timer_ = 0;
    }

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
  }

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
      case SDL_MOUSEWHEEL: {
        float amount = e.wheel.preciseY != 0.0f ? e.wheel.preciseY : float(e.wheel.y);
        if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) amount = -amount;
        wheel_ += amount * 48.0f;
        break;
      }
      case SDL_KEYDOWN:
        if (e.key.keysym.sym == SDLK_ESCAPE) {
          if (chrome_.search_focused) chrome_.search_focused = false;
          else if (chrome_.search_text.size()) chrome_.search_text.clear();
        } else if (e.key.keysym.sym == SDLK_TAB) {
          int idx = (int(chrome_.active) + 1) % 4;
          navigate(Screen(idx));
        } else if ((e.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) && e.key.keysym.sym == SDLK_f) {
          chrome_.search_focused = true;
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
        if (chrome_.search_focused) chrome_.search_text += e.text.text;
        break;
    }
  }
  // SDL doesn't always deliver motion before click; keep mx_/my_ current.
}

void App::navigate(Screen s) {
  if (chrome_.active != s) transition_ = 0.0f;
  chrome_.active = s;
  chrome_.search_text.clear();
  chrome_.search_focused = false;
  updates_state_.scroll = 0;
  installed_state_.scroll = 0;
  history_state_.scroll = 0;
  settings_state_.scroll = 0;
}

void App::show_toast(const std::string& text, float seconds) {
  toast_text_ = text;
  toast_timer_ = seconds;
  toast_total_ = seconds;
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
    if (hit(sidebar_layout_.nav_items[i])) navigate(Screen(i));
  }
  if (hit(sidebar_layout_.scan_button)) {
    engine_.scan(true);
    show_toast("Scanning for updates\u2026");
  }

  // Top bar.
  if (hit(topbar_layout_.theme_button)) {
    set_theme_mode(theme_mode_ == ThemeMode::Dark ? ThemeMode::Light : ThemeMode::Dark);
    Settings next = engine_.settings();
    next.theme_mode = int(theme_mode_);
    engine_.commit_settings(next);
  }
  if (hit(topbar_layout_.refresh_button)) {
    engine_.check_all();
    show_toast("Checking all apps\u2026");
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
                      ? std::min(1.0f, transition_ + dt / 0.28f)
                      : 1.0f;
  }
  chrome_.mouse_down = mouse_down_;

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
  chrome_.search_hover = input.hovered(topbar_layout_.search);

  // --- Sidebar ---
  sidebar_layout_ = draw_sidebar(c, fonts_, theme_, sidebar_rect_, chrome_, engine_.update_count(),
                                 int(engine_.snapshot().apps.size()));

  // --- Top bar ---
  std::string title, subtitle;
  bool show_search = true;
  switch (chrome_.active) {
    case Screen::Updates:
      title = "Updates";
      subtitle = "Known updates, checked against official sources";
      break;
    case Screen::Installed:
      title = "Installed";
      subtitle = "Everything NewLeaf found on this machine";
      break;
    case Screen::History:
      title = "History";
      subtitle = "Downloads opened, failures, and completed checks";
      show_search = false;
      break;
    case Screen::Settings:
      title = "Settings";
      subtitle = "Tune how NewLeaf behaves";
      show_search = false;
      break;
  }
  topbar_layout_ = draw_top_bar(c, fonts_, theme_, topbar_rect_, chrome_, title, subtitle, show_search);

  // Shell-level hits that don't depend on the view.
  if (input.clicked) handle_shell_click();

  // --- Content ---
  // The active view draws and reports actions; it also reads hover/click from
  // the same pointer state so what you see is exactly what you can click.
  AppSnapshot snap = engine_.snapshot();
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
    Settings settings = engine_.settings();
    Settings before = settings;
    ThemeMode before_mode = theme_mode_;
    result = draw_settings_view(c, fonts_, theme_, content_rect_, settings, theme_mode_, settings_state_, snap,
                                input);
    settings.theme_mode = int(theme_mode_);
    if (settings != before || before_mode != theme_mode_) {
      if (settings.launch_at_login != before.launch_at_login &&
          !platform::set_launch_at_login(settings.launch_at_login)) {
        settings.launch_at_login = before.launch_at_login;
        show_toast("Could not change launch at login on this system");
      }
      engine_.commit_settings(settings);
      apply_theme();
    }
  }

  if (transition_ < 1.0f) {
    float e = ease::out_cubic(transition_);
    Color veil = theme_.window_bg.with_alpha(1.0f - e);
    c->fill_rect(content_rect_, veil);
  }

  // Apply view actions.
  switch (result.action) {
    case ViewAction::UpdateAll:
      engine_.update_all();
      show_toast("Opening official download pages\u2026", 3.0f);
      break;
    case ViewAction::Scan:
      engine_.scan(true);
      show_toast("Scanning for updates\u2026");
      break;
    case ViewAction::UpdateApp: {
      std::string name = result.app_id;
      for (const auto& a : snap.apps) if (a.id == result.app_id) name = a.name;
      engine_.update_app(result.app_id);
      show_toast("Opening the official download for " + name + "\u2026");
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
      show_toast("History cleared", 2.0f);
      break;
    case ViewAction::OpenApp: {
      for (const auto& a : snap.apps) {
        if (a.id != result.app_id) continue;
        if (a.install_path.empty() || !platform::open_path(a.install_path))
          show_toast("Install location is not available for " + a.name);
        break;
      }
      break;
    }
    case ViewAction::OpenReleaseNotes:
      if (!platform::open_url("https://github.com/Makerxm800/NewLeaf/releases"))
        show_toast("Could not open release notes");
      break;
    case ViewAction::Navigate:
      navigate(result.navigate_to);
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
  float elapsed = toast_total_ > 0 ? toast_total_ - toast_timer_ : 1.0f;
  float in = clampf(elapsed / 0.25f, 0.0f, 1.0f);
  float out = clampf(toast_timer_ / 0.35f, 0.0f, 1.0f);
  float alpha = std::min(ease::out_cubic(in), out);
  float tw = c->text_width(fonts_.pick(FontWeight::Medium), toast_text_, FontWeight::Medium, type::label);
  Rect box(logical_w_ * 0.5f - (tw + 40) * 0.5f, logical_h_ - 68 + (1.0f - alpha) * 10.0f, tw + 40, 40);
  c->drop_shadow(box, Corners(12), Color::rgba(0x000000, uint8_t(0x40 * alpha)), 0.0f, 16.0f, 0.0f, 6.0f);
  c->fill_round_rect(box, 12, theme_.dark ? Color::rgba(0x1F2D25, uint8_t(0xF0 * alpha))
                                          : Color::rgba(0x16241A, uint8_t(0xF0 * alpha)));
  c->draw_text_centered(fonts_.pick(FontWeight::Medium), toast_text_, box,
                        Color::rgba(0xFFFFFF, uint8_t(0xEC * alpha)), FontWeight::Medium, type::label,
                        TextAlign::Center);
}

} // namespace nl
