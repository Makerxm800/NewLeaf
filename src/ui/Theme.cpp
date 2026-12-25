#include "ui/Theme.h"

namespace nl {

namespace {
Color hex(uint32_t h) { return Color::rgb(h); }
Color hexa(uint32_t h, uint8_t a) { return Color::rgba(h, a); }
} // namespace

Theme Theme::make_light() {
  Theme t;
  t.dark = false;

  t.window_bg = hex(0xF4F6F4);
  t.sidebar_bg = hex(0xECEFEA);
  t.surface = hex(0xFFFFFF);
  t.surface_hover = hex(0xF1F5EF);
  t.surface_raised = hex(0xFFFFFF);
  t.surface_sunken = hex(0xE9EEE8);
  t.hairline = hexa(0x1E3A24, 0x1A);
  t.hairline_strong = hexa(0x1E3A24, 0x2E);

  t.text_primary = hex(0x16241A);
  t.text_secondary = hex(0x43564A);
  t.text_tertiary = hex(0x63766A);
  t.text_on_accent = hex(0xFFFFFF);

  t.accent = hex(0x22A45D);
  t.accent_hover = hex(0x1E9454);
  t.accent_pressed = hex(0x197E47);
  t.accent_soft = hexa(0x22A45D, 0x1F);
  t.accent_text = hex(0x157A43);

  t.success = hex(0x22A45D);
  t.success_soft = hexa(0x22A45D, 0x1C);
  t.warning = hex(0xD98A17);
  t.warning_soft = hexa(0xD98A17, 0x22);
  t.danger = hex(0xD64545);
  t.danger_soft = hexa(0xD64545, 0x1C);
  t.info = hex(0x2F77D6);
  t.info_soft = hexa(0x2F77D6, 0x1C);

  t.shadow = hexa(0x14210F, 0x12);
  t.overlay = hexa(0x101A0C, 0x60);

  t.hero_from = hex(0xE3F1E7);
  t.hero_to = hex(0xF4F6F4);
  return t;
}

Theme Theme::make_dark() {
  Theme t;
  t.dark = true;

  // Dark palette is deliberately high-contrast: Haidar could not see
  // off-toggles/icons/badges against the old near-black surfaces.
  t.window_bg = hex(0x0F1411);
  t.sidebar_bg = hex(0x171E19);
  t.surface = hex(0x1F2822);
  t.surface_hover = hex(0x2C382F);
  t.surface_raised = hex(0x28332B);
  t.surface_sunken = hex(0x0C110E);
  t.hairline = hexa(0xE2F7E8, 0x38);
  t.hairline_strong = hexa(0xE2F7E8, 0x66);

  t.text_primary = hex(0xF7FBF8);
  t.text_secondary = hex(0xD6E4DA);
  t.text_tertiary = hex(0xB9CCBF);
  t.text_on_accent = hex(0x06120B);

  t.accent = hex(0x46E084);
  t.accent_hover = hex(0x5FEA96);
  t.accent_pressed = hex(0x34C96F);
  t.accent_soft = hexa(0x46E084, 0x38);
  t.accent_text = hex(0x82F2AC);

  t.success = hex(0x4ADE80);
  t.success_soft = hexa(0x4ADE80, 0x30);
  t.warning = hex(0xF8C65C);
  t.warning_soft = hexa(0xF8C65C, 0x34);
  t.danger = hex(0xFF7B72);
  t.danger_soft = hexa(0xFF7B72, 0x34);
  t.info = hex(0x82B8FF);
  t.info_soft = hexa(0x82B8FF, 0x34);

  t.shadow = hexa(0x000000, 0x40);
  t.overlay = hexa(0x020604, 0xA0);

  t.hero_from = hex(0x1D4029);
  t.hero_to = hex(0x101512);
  return t;
}

const uint32_t Theme::kAccents[5] = {0x22A45D, 0x3B82C4, 0x9B6BD6, 0xD98A17, 0xD45B7C};

Color Theme::accent_for_index(int index) {
  if (index < 0 || index >= 5) index = 0;
  return Color::rgb(kAccents[index]);
}

Theme Theme::with_accent(Color accent) const {
  Theme t = *this;
  t.accent = accent;
  t.accent_hover = dark ? accent.lighten(0.12f) : accent.darken(0.08f);
  t.accent_pressed = dark ? accent.darken(0.10f) : accent.darken(0.18f);
  t.accent_soft = accent.with_alpha(dark ? 0.24f : 0.12f);
  t.accent_text = dark ? accent.lighten(0.32f) : accent.darken(0.22f);
  return t;
}

Theme Theme::from_mode(ThemeMode mode, bool system_prefers_dark) {
  switch (mode) {
    case ThemeMode::Light: return make_light();
    case ThemeMode::Dark: return make_dark();
    case ThemeMode::System: return system_prefers_dark ? make_dark() : make_light();
  }
  return make_light();
}

} // namespace nl
