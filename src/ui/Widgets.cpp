#include "ui/Widgets.h"

#include "gfx/Font.h"

#include <cmath>

namespace nl {

Font* UiFonts::pick(FontWeight w) const {
  switch (w) {
    case FontWeight::Regular: return regular;
    case FontWeight::Medium: return medium;
    case FontWeight::SemiBold: return semibold;
    case FontWeight::Bold: return bold;
  }
  return regular;
}

Color seed_color(uint32_t seed, bool dark) {
  // A palette of tasteful hues that read well on both light and dark surfaces.
  static const uint32_t hues[] = {0x2F9E6B, 0x3B82C4, 0x9B6BD6, 0xD48A3B, 0xD45B7C, 0x2FA4A0,
                                  0xB0682F, 0x5A7BD4, 0x5FA53B, 0xC25B5B};
  uint32_t h = hues[seed % (sizeof(hues) / sizeof(hues[0]))];
  Color base = Color::rgb(h);
  if (dark) {
    // Lift and desaturate slightly for dark surfaces.
    return base.mix(Color(255, 255, 255), 0.18f);
  }
  return base;
}

namespace {

Color button_bg(const Theme& t, ButtonStyle style, bool hover, bool pressed, bool enabled) {
  Color c;
  switch (style) {
    case ButtonStyle::Primary:
      c = pressed ? t.accent_pressed : (hover ? t.accent_hover : t.accent);
      break;
    case ButtonStyle::Secondary:
      c = pressed ? t.surface_sunken.darken(0.04f) : (hover ? t.surface_hover : t.surface);
      break;
    case ButtonStyle::Ghost:
      c = pressed ? t.surface_sunken : (hover ? t.surface_hover : Color(0, 0, 0, 0));
      break;
    case ButtonStyle::Danger:
      c = pressed ? t.danger.darken(0.12f) : (hover ? t.danger.lighten(0.06f) : t.danger);
      break;
    case ButtonStyle::Soft:
      c = pressed ? t.accent_soft.mix(t.accent, 0.28f) : (hover ? t.accent_soft.mix(t.accent, 0.16f) : t.accent_soft);
      break;
  }
  if (!enabled) c = c.mix(t.surface_sunken, 0.55f);
  return c;
}

Color button_fg(const Theme& t, ButtonStyle style, bool enabled) {
  Color c;
  switch (style) {
    case ButtonStyle::Primary: c = t.text_on_accent; break;
    case ButtonStyle::Danger: c = Color(255, 255, 255); break;
    case ButtonStyle::Soft: c = t.accent_text; break;
    case ButtonStyle::Secondary: c = t.text_primary; break;
    case ButtonStyle::Ghost: c = t.text_secondary; break;
  }
  if (!enabled) c = c.with_alpha(0.45f);
  return c;
}

} // namespace

void draw_card(Canvas* c, const Theme& t, const Rect& box, float radius, bool raised, Color fill) {
  if (fill.a == 0) fill = t.surface;
  if (raised) {
    c->drop_shadow(box, Corners(radius), t.shadow, 0.0f, 18.0f, 0.0f, 8.0f);
  }
  c->fill_round_rect(box, radius, fill);
  c->stroke_round_rect(box.inset(0.5f), radius, 1.0f, t.hairline);
}

void draw_app_tile(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box, const std::string& glyph,
                   uint32_t seed, float radius) {
  Color base = seed_color(seed, t.dark);
  Color top = base.lighten(t.dark ? 0.12f : 0.18f);
  c->fill_round_rect(box, Corners(radius), Gradient{top, base});
  // Soft top highlight.
  c->fill_round_rect(Rect(box.x, box.y, box.w, box.h * 0.5f), Corners(radius, radius, 0, 0),
                     Color::rgba(0xFFFFFF, t.dark ? 0x14 : 0x26));
  float size = box.h * 0.42f;
  Color fg = Color::rgba(0xFFFFFF, 0xE8);
  c->draw_text_centered(fonts.pick(FontWeight::Bold), glyph, box, fg, FontWeight::Bold, size, TextAlign::Center);
}

ButtonResult draw_button(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box,
                         const std::string& label, ButtonStyle style, bool hover, bool pressed, Icon icon,
                         bool show_icon, bool enabled, float radius) {
  ButtonResult r;
  r.hovered = hover;
  r.pressed = pressed && enabled;
  Color bg = button_bg(t, style, hover, pressed, enabled);
  Color fg = button_fg(t, style, enabled);

  // Depth: primary/danger get a soft shadow.
  if ((style == ButtonStyle::Primary || style == ButtonStyle::Danger) && enabled && !pressed) {
    Color sh = style == ButtonStyle::Danger ? t.danger.with_alpha(0.28f) : t.accent.with_alpha(0.30f);
    c->drop_shadow(box, Corners(radius), sh, 0.0f, 10.0f, 0.0f, 3.0f);
  }
  if (style == ButtonStyle::Secondary) {
    c->fill_round_rect(box, radius, bg);
    c->stroke_round_rect(box.inset(0.5f), radius, 1.0f, t.hairline_strong);
  } else if (bg.a > 0) {
    Rect draw = box;
    if (pressed && enabled) draw = box.offset(0, 1.0f);
    c->fill_round_rect(draw, radius, bg);
    if (style == ButtonStyle::Primary || style == ButtonStyle::Danger) {
      c->fill_round_rect(Rect(draw.x, draw.y, draw.w, draw.h * 0.5f), Corners(radius, radius, 0, 0),
                         Color::rgba(0xFFFFFF, 0x14));
    }
  }

  float fs = type::label;
  float tw = c->text_width(fonts.pick(FontWeight::SemiBold), label, FontWeight::SemiBold, fs);
  float iconW = show_icon ? (fs + 8.0f) : 0.0f;
  float totalW = tw + iconW;
  float startX = box.cx() - totalW * 0.5f;
  if (show_icon) {
    Rect ib(startX, box.cy() - fs * 0.5f, fs, fs);
    draw_icon(c, icon, ib, fg, 1.7f);
    startX += iconW;
  }
  Rect tb(startX, box.y, tw, box.h);
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), label, tb, fg, FontWeight::SemiBold, fs, TextAlign::Left);
  return r;
}

ButtonResult draw_icon_button(Canvas* c, const Theme& t, const Rect& box, Icon icon, bool hover, bool pressed,
                              bool enabled, Color tint) {
  ButtonResult r;
  r.hovered = hover;
  r.pressed = pressed && enabled;
  if (hover && enabled) {
    c->fill_round_rect(box, std::min(box.w, box.h) * 0.5f, t.surface_hover.with_alpha(t.dark ? 0.9f : 1.0f));
  }
  Color fg = tint.a ? tint : t.text_secondary;
  if (!enabled) fg = fg.with_alpha(0.4f);
  Rect ib = box.inset(std::min(box.w, box.h) * 0.28f);
  draw_icon(c, icon, ib, fg, 1.8f);
  return r;
}

bool draw_toggle(Canvas* c, const Theme& t, const Rect& box, bool on, bool hover) {
  float h = box.h;
  Rect track(box.x, box.cy() - h * 0.5f, box.w, h);
  Color offTrack = t.dark ? Color::rgba(0xFFFFFF, 0x1E) : Color::rgba(0x1E3A24, 0x22);
  Color bg = on ? t.accent : offTrack;
  if (hover && !on) bg = offTrack.lighten(0.06f);
  c->fill_round_rect(track, h * 0.5f, bg);
  float knobR = h * 0.5f - 3.0f;
  float knobX = on ? track.right() - knobR - 3.0f : track.x + knobR + 3.0f;
  c->drop_shadow(Rect(knobX - knobR, track.cy() - knobR, knobR * 2, knobR * 2), Corners(knobR),
                 Color::rgba(0x000000, 0x30), 0.0f, 4.0f, 0.0f, 1.0f);
  c->fill_circle(knobX, track.cy(), knobR, Color(255, 255, 255));
  return false;
}

int draw_segmented(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box, const std::string* labels,
                   int count, int selected, int hover_index) {
  (void)hover_index;
  c->fill_round_rect(box, radius::lg, t.surface_sunken);
  float segW = box.w / float(count);
  int result = -1;
  // Draw selection pill first.
  if (selected >= 0 && selected < count) {
    Rect pill(box.x + segW * selected + 3, box.y + 3, segW - 6, box.h - 6);
    c->drop_shadow(pill, Corners(radius::md), t.shadow, 0.0f, 6.0f, 0.0f, 1.0f);
    c->fill_round_rect(pill, radius::md, t.surface);
  }
  for (int i = 0; i < count; ++i) {
    Rect cell(box.x + segW * i, box.y, segW, box.h);
    bool isSel = i == selected;
    Color fg = isSel ? t.text_primary : t.text_secondary;
    c->draw_text_centered(fonts.pick(isSel ? FontWeight::SemiBold : FontWeight::Medium), labels[i], cell, fg,
                          isSel ? FontWeight::SemiBold : FontWeight::Medium, type::label, TextAlign::Center);
  }
  return result;
}

bool draw_search_field(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box, const std::string& text,
                       bool focused, bool hover, bool has_query) {
  Color fill = t.surface_sunken;
  if (hover) fill = fill.lighten(t.dark ? 0.05f : 0.02f);
  c->fill_round_rect(box, radius::lg, fill);
  if (focused) {
    c->stroke_round_rect(box.inset(0.5f), radius::lg, 1.6f, t.accent);
  } else {
    c->stroke_round_rect(box.inset(0.5f), radius::lg, 1.0f, t.hairline);
  }
  float iconSize = 15.0f;
  Rect ib(box.x + 12, box.cy() - iconSize * 0.5f, iconSize, iconSize);
  draw_icon(c, Icon::Search, ib, has_query ? t.text_secondary : t.text_tertiary, 1.8f);
  std::string shown = text;
  bool placeholder = shown.empty();
  if (placeholder) shown = "Search apps";
  Color fg = placeholder ? t.text_tertiary : t.text_primary;
  Rect tb(box.x + 12 + iconSize + 8, box.y, box.w - iconSize - 44, box.h);
  c->draw_text_centered(fonts.pick(FontWeight::Regular), shown, tb, fg, FontWeight::Regular, type::body,
                        TextAlign::Left);
  if (focused) {
    float tw = placeholder ? 0.0f : c->text_width(fonts.pick(FontWeight::Regular), text, FontWeight::Regular, type::body);
    float caretX = tb.x + tw + 1.0f;
    c->fill_rect(Rect(caretX, box.cy() - 8, 1.6f, 16), t.accent);
  }
  return focused;
}

void draw_badge(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& text, Color bg, Color fg,
                bool dot) {
  c->fill_round_rect(box, box.h * 0.5f, bg);
  float pad = 8.0f;
  float dotW = dot ? 8.0f : 0.0f;
  float tw = c->text_width(fonts.pick(FontWeight::SemiBold), text, FontWeight::SemiBold, type::micro);
  float total = tw + dotW;
  float startX = box.cx() - total * 0.5f;
  if (dot) {
    c->fill_circle(startX + 3.0f, box.cy(), 2.5f, fg);
    startX += dotW;
  }
  Rect tb(startX, box.y, tw + 2, box.h);
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), text, tb, fg, FontWeight::SemiBold, type::micro,
                        TextAlign::Left);
  (void)pad;
}

void draw_progress(Canvas* c, const Theme& t, const Rect& box, float p, Color fill, float rad) {
  c->fill_round_rect(box, rad, t.dark ? Color::rgba(0xFFFFFF, 0x16) : Color::rgba(0x1E3A24, 0x12));
  p = saturate(p);
  if (p <= 0.001f) return;
  float w = std::max(box.h, box.w * p);
  c->fill_round_rect(Rect(box.x, box.y, w, box.h), rad, fill);
  // Sheen along the top of the fill.
  c->fill_round_rect(Rect(box.x, box.y, w, box.h * 0.5f), Corners(rad, rad, 0, 0), Color::rgba(0xFFFFFF, 0x18));
}

void draw_section_label(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& text, Color color) {
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), text, box, color, FontWeight::SemiBold, type::micro,
                        TextAlign::Left);
}

void draw_tooltip(Canvas* c, const UiFonts& fonts, const Theme& t, Vec2 anchor, const std::string& text) {
  float tw = c->text_width(fonts.pick(FontWeight::Medium), text, FontWeight::Medium, type::caption);
  Rect box(anchor.x, anchor.y, tw + 20, 28);
  c->drop_shadow(box, Corners(8), Color::rgba(0x000000, 0x40), 0.0f, 10.0f, 0.0f, 3.0f);
  Color bg = t.dark ? Color::rgba(0x1B2720, 0xF2) : Color::rgba(0x16241A, 0xF2);
  c->fill_round_rect(box, 8, bg);
  c->draw_text_centered(fonts.pick(FontWeight::Medium), text, box, Color::rgba(0xFFFFFF, 0xEC), FontWeight::Medium,
                        type::caption, TextAlign::Center);
}

void draw_avatar(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& initials, Color bg, Color fg) {
  c->fill_circle(box.cx(), box.cy(), std::min(box.w, box.h) * 0.5f, bg);
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), initials, box, fg, FontWeight::SemiBold, box.h * 0.38f,
                        TextAlign::Center);
}

} // namespace nl
