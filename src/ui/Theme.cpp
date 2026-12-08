#include "ui/Theme.h"

namespace nl {

namespace {
Color hex(uint32_t h) { return Color::rgb(h); }
Color hexa(uint32_t h, uint8_t a) { return Color::rgba(h, a); }
} // namespace

Theme Theme::make_light() {
  Theme t;
  t.dark = false;

  t.window_bg = hex(0xF2F4F1);
  t.sidebar_bg = hex(0xE9EDE7);
  t.surface = hex(0xFFFFFF);
  t.surface_hover = hex(0xF1F5EF);
  t.surface_raised = hex(0xFFFFFF);
  t.surface_sunken = hex(0xEDF1E9);
  t.hairline = hexa(0x1E3A24, 0x1A);
  t.hairline_strong = hexa(0x1E3A24, 0x2E);

  t.text_primary = hex(0x16241A);
  t.text_secondary = hex(0x5A6B5E);
  t.text_tertiary = hex(0x8B9A8E);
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

  t.hero_from = hex(0xE6F4EA);
  t.hero_to = hex(0xF2F4F1);
  return t;
}

Theme Theme::make_dark() {
  Theme t;
  t.dark = true;

  t.window_bg = hex(0x0E1512);
  t.sidebar_bg = hex(0x111A15);
  t.surface = hex(0x16211B);
  t.surface_hover = hex(0x1D2A22);
  t.surface_raised = hex(0x1B2720);
  t.surface_sunken = hex(0x101914);
  t.hairline = hexa(0xD8F5E0, 0x14);
  t.hairline_strong = hexa(0xD8F5E0, 0x24);

  t.text_primary = hex(0xECF5EE);
  t.text_secondary = hex(0x9DB0A3);
  t.text_tertiary = hex(0x6F8277);
  t.text_on_accent = hex(0x06120B);

  t.accent = hex(0x3BD37A);
  t.accent_hover = hex(0x52E08C);
  t.accent_pressed = hex(0x2FBE6B);
  t.accent_soft = hexa(0x3BD37A, 0x1E);
  t.accent_text = hex(0x66E29B);

  t.success = hex(0x3BD37A);
  t.success_soft = hexa(0x3BD37A, 0x1A);
  t.warning = hex(0xE8B25B);
  t.warning_soft = hexa(0xE8B25B, 0x20);
  t.danger = hex(0xEF6B6B);
  t.danger_soft = hexa(0xEF6B6B, 0x20);
  t.info = hex(0x6DA8F0);
  t.info_soft = hexa(0x6DA8F0, 0x20);

  t.shadow = hexa(0x000000, 0x40);
  t.overlay = hexa(0x020604, 0xA0);

  t.hero_from = hex(0x14281C);
  t.hero_to = hex(0x0E1512);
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
  t.accent_soft = accent.with_alpha(dark ? 0.14f : 0.12f);
  t.accent_text = dark ? accent.lighten(0.20f) : accent.darken(0.22f);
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
