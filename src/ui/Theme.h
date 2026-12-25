// NewLeaf — design tokens. A single source of truth for the modern UI palette,
// spacing scale, radii and typography sizes, for both light and dark themes.
#pragma once

#include "gfx/Types.h"

#include <string>

namespace nl {

enum class ThemeMode { Light, Dark, System };

// Semantic colors. Each role maps to a concrete value in the active theme.
struct Theme {
  bool dark = false;

  // Surfaces
  Color window_bg;       // outermost background
  Color sidebar_bg;      // navigation rail
  Color surface;         // cards, panels
  Color surface_hover;   // card hover wash
  Color surface_raised;  // popovers, modals
  Color surface_sunken;  // insets, track backgrounds
  Color hairline;        // 1px borders / dividers
  Color hairline_strong; // stronger separators

  // Text
  Color text_primary;
  Color text_secondary;
  Color text_tertiary;
  Color text_on_accent;

  // Accents
  Color accent;          // NewLeaf green
  Color accent_hover;
  Color accent_pressed;
  Color accent_soft;     // translucent accent background
  Color accent_text;     // accent-tinted text on soft bg

  // Status
  Color success;
  Color success_soft;
  Color warning;
  Color warning_soft;
  Color danger;
  Color danger_soft;
  Color info;
  Color info_soft;

  // Effects
  Color shadow;          // card shadow color (already low alpha)
  Color overlay;         // modal scrim

  // Gradients
  Color hero_from;
  Color hero_to;


  // Pre-defined accent swatches (index-stable, persisted in settings).
  static const uint32_t kAccents[5];
  static Color accent_for_index(int index);

  // Returns a copy re-tinted to the given accent color (hover/pressed/soft/text
  // roles recomputed for the light/dark variant).
  Theme with_accent(Color accent) const;

  static Theme make_dark();
  static Theme make_light();

  static Theme from_mode(ThemeMode mode, bool system_prefers_dark);
};

// Spacing scale (in logical px).
namespace space {
constexpr float xs = 4;
constexpr float sm = 8;
constexpr float md = 12;
constexpr float lg = 16;
constexpr float xl = 24;
constexpr float xxl = 32;
constexpr float xxxl = 48;
} // namespace space

namespace radius {
constexpr float sm = 6;
constexpr float md = 8;
constexpr float lg = 12;
constexpr float xl = 14;
constexpr float xxl = 18;
constexpr float pill = 999;
} // namespace radius

namespace type {
constexpr float display = 28;
constexpr float title = 20;
constexpr float heading = 17;
constexpr float body = 14.5f;
constexpr float label = 13.5f;
constexpr float caption = 12.5f;
constexpr float micro = 11.5f;
} // namespace type

} // namespace nl
