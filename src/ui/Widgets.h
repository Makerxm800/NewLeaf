// NewLeaf — immediate-mode widget helpers built on Canvas.
//
// The app draws every frame from scratch; interaction state that must persist
// (hover, press, focus, scroll, animation) lives in the owning view and is
// passed in. Widgets return whether they were clicked this frame.
#pragma once

#include "gfx/Canvas.h"
#include "gfx/Types.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <string>

namespace nl {

class Font;

// Shared typography context so every widget draws consistently.
struct UiFonts {
  Font* regular = nullptr;
  Font* medium = nullptr;
  Font* semibold = nullptr;
  Font* bold = nullptr;

  Font* pick(FontWeight w) const;
};

// Animation state for a widget, advanced by tick() with exponential easing
// so motion is frame-rate independent and settles smoothly.
struct Anim {
  float t = 0.0f;
  float target = 0.0f;
  float speed = 16.0f;
  bool initialized = false;

  void set(bool on) { target = on ? 1.0f : 0.0f; }
  void tick(float dt, bool enabled = true) {
    if (!initialized || !enabled || dt <= 0.0f) {
      if (!initialized || !enabled) t = target;
      initialized = true;
      return;
    }
    float k = 1.0f - std::exp(-speed * dt);
    t += (target - t) * k;
    if (std::fabs(target - t) < 0.001f) t = target;
    t = clampf(t, 0.0f, 1.0f);
  }
};

// Per-frame animation context set by the app shell before drawing.
void set_animation_context(float dt, bool enabled, float clock_seconds);
bool animations_enabled();
float animation_dt();

// Button visual variants.
enum class ButtonStyle { Primary, Secondary, Ghost, Danger, Soft };

struct ButtonResult {
  bool clicked = false;
  bool hovered = false;
  bool pressed = false;
};

// A pill/rounded button with optional leading icon. `hover` and `pressed` are
// inputs from the view's hit-testing pass.
ButtonResult draw_button(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box,
                         const std::string& label, ButtonStyle style, bool hover, bool pressed,
                         Icon icon = Icon::Leaf, bool show_icon = false, bool enabled = true,
                         float radius = radius::lg);

// An icon-only round/circular button. tint alpha 0 = no tint
// (a default Color() is opaque black, which made icons invisible on dark).
ButtonResult draw_icon_button(Canvas* c, const Theme& theme, const Rect& box, Icon icon, bool hover,
                              bool pressed, bool enabled = true, Color tint = Color(0, 0, 0, 0));

// A card surface with a subtle border and optional shadow.
void draw_card(Canvas* c, const Theme& theme, const Rect& box, float radius = radius::xl,
               bool raised = false, Color fill = Color(0, 0, 0, 0));

// A toggle switch. Returns true when clicked.
bool draw_toggle(Canvas* c, const Theme& theme, const Rect& box, bool on, bool hover,
                 bool enabled = true, const std::string& id = std::string());

// A segmented control. Returns the newly selected index, or -1 if unchanged.
int draw_segmented(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box,
                   const std::string* labels, int count, int selected, int hover_index);

// A search field. `text` is displayed; returns whether it is focused/clicked.
bool draw_search_field(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box,
                       const std::string& text, bool focused, bool hover, bool has_query,
                       const std::string& placeholder = "Search apps");

// A small status pill (e.g. "3 updates", "Up to date").
void draw_badge(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& text, Color bg, Color fg,
                bool dot = false);

// A progress bar.
void draw_progress(Canvas* c, const Theme& theme, const Rect& box, float t, Color fill, float radius = 999,
                   bool animated = true);

// A section label (small, uppercase, tracked).
void draw_section_label(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& text, Color color);

// Draw the app's real icon when available, else the initial-tile fallback.
struct InstalledApp;
void draw_app_icon(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box,
                   const InstalledApp& app, float radius = 10.0f);
void draw_app_icon_by_id(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box,
                         const std::string& app_id, const std::string& name,
                         const std::string& glyph, float radius = 10.0f);

// Draw a colored initial "app icon" tile with the app's fallback glyph.
void draw_app_tile(Canvas* c, const UiFonts& fonts, const Theme& theme, const Rect& box, const std::string& glyph,
                   uint32_t seed, float radius = 10.0f);

// Tooltip bubble. Call last, after content.
void draw_tooltip(Canvas* c, const UiFonts& fonts, const Theme& theme, Vec2 anchor, const std::string& text);

// Avatar-style circular badge with initials.
void draw_avatar(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& initials, Color bg, Color fg);

// Deterministic pleasant hue from a string seed, tinted toward the theme.
Color seed_color(uint32_t seed, bool dark);

} // namespace nl
