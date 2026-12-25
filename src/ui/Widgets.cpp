#include "ui/Widgets.h"

#include "app/Model.h"
#include "gfx/Font.h"
#include "ui/AppIcons.h"

#include <cmath>
#include <unordered_map>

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

namespace {
float g_anim_dt = 0.016f;
bool g_anim_enabled = true;
float g_anim_clock = 0.0f;
std::unordered_map<std::string, Anim>& anim_registry() {
  static std::unordered_map<std::string, Anim> registry;
  return registry;
}
float animated(const std::string& key, bool on, float speed = 16.0f) {
  Anim& a = anim_registry()[key];
  a.speed = speed;
  a.set(on);
  a.tick(g_anim_dt, g_anim_enabled);
  return a.t;
}
std::string rect_key(const char* kind, const Rect& r, const std::string& label) {
  return std::string(kind) + ":" + label + ":" + std::to_string(int(r.x)) + ":" +
         std::to_string(int(r.w)) + "x" + std::to_string(int(r.h));
}
}  // namespace

void set_animation_context(float dt, bool enabled, float clock_seconds) {
  g_anim_dt = dt;
  g_anim_enabled = enabled;
  g_anim_clock = clock_seconds;
}
bool animations_enabled() { return g_anim_enabled; }
float animation_dt() { return g_anim_dt; }

Color seed_color(uint32_t seed, bool dark) {
  // A palette of tasteful hues that read well on both light and dark surfaces.
  static const uint32_t hues[] = {0x2F9E6B, 0x3B82C4, 0x9B6BD6, 0xD48A3B, 0xD45B7C, 0x2FA4A0,
                                  0xB0682F, 0x5A7BD4, 0x5FA53B, 0xC25B5B};
  uint32_t h = hues[seed % (sizeof(hues) / sizeof(hues[0]))];
  Color base = Color::rgb(h);
  if (dark) {
    // Lift and desaturate slightly for dark surfaces.
    return base.mix(Color(255, 255, 255), 0.06f);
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
    case ButtonStyle::Ghost: c = t.dark ? t.text_primary : t.text_secondary; break;
  }
  if (!enabled) c = c.with_alpha(0.68f);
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
  if (t.dark) {
    // Saturated solid tile + white bold letters: the old 20%-alpha tint
    // was dark-on-dark and unreadable in dark mode.
    c->fill_round_rect(box, radius, base.darken(0.10f));
    c->stroke_round_rect(box.inset(0.5f), radius, 1.2f, Color::rgba(0xFFFFFF, 0x59));
  } else {
    c->fill_round_rect(box, radius, base.with_alpha(0.14f));
    c->stroke_round_rect(box.inset(0.5f), radius, 1.0f, base.with_alpha(0.20f));
  }
  float size = box.h * 0.38f;
  Color fg = t.dark ? Color(255, 255, 255) : base.darken(0.12f);
  c->draw_text_centered(fonts.pick(FontWeight::Bold), glyph, box, fg, FontWeight::Bold, size,
                        TextAlign::Center);
}

ButtonResult draw_button(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box,
                         const std::string& label, ButtonStyle style, bool hover, bool pressed, Icon icon,
                         bool show_icon, bool enabled, float radius) {
  ButtonResult r;
  r.hovered = hover;
  r.pressed = pressed && enabled;
  float hover_t = animated(rect_key("btn-hover", box, label), hover && enabled, 18.0f);
  float press_t = animated(rect_key("btn-press", box, label), pressed && enabled, 26.0f);
  Color bg = button_bg(t, style, false, false, enabled)
                 .mix(button_bg(t, style, true, false, enabled), hover_t)
                 .mix(button_bg(t, style, true, true, enabled), press_t);
  Color fg = button_fg(t, style, enabled);

  // Depth: primary/danger get a soft shadow.
  if ((style == ButtonStyle::Primary || style == ButtonStyle::Danger) && enabled) {
    Color sh = style == ButtonStyle::Danger ? t.danger : t.accent;
    c->drop_shadow(box.offset(0, -hover_t * 1.0f), Corners(radius),
                   sh.with_alpha(0.16f + 0.14f * hover_t - 0.10f * press_t), 0.0f,
                   8.0f + 6.0f * hover_t, 0.0f, 2.0f + hover_t);
  }
  Rect draw = box.inset(press_t * 1.0f, press_t * 0.75f).offset(0, -hover_t * 0.5f + press_t * 0.5f);
  if (style == ButtonStyle::Secondary) {
    c->fill_round_rect(draw, radius, bg);
    c->stroke_round_rect(draw.inset(0.5f), radius, 1.0f,
                         t.hairline_strong.mix(t.accent, hover_t * 0.35f));
  } else if (bg.a > 0) {
    c->fill_round_rect(draw, radius, bg);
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

ButtonResult draw_icon_button(Canvas* c, const Theme& t, const Rect& box, Icon icon, bool hover,
                              bool pressed, bool enabled, Color tint) {
  ButtonResult r;
  r.hovered = hover;
  r.pressed = pressed && enabled;
  float hover_t = animated(rect_key("icon-hover", box, std::to_string(int(icon))), hover && enabled, 18.0f);
  float press_t = animated(rect_key("icon-press", box, std::to_string(int(icon))), pressed && enabled, 26.0f);
  if (hover_t > 0.01f) {
    Rect bg = box.inset((1.0f - hover_t) * 3.0f + press_t * 1.0f);
    c->fill_round_rect(bg, std::min(bg.w, bg.h) * 0.32f,
                       t.surface_hover.with_alpha((t.dark ? 0.9f : 1.0f) * hover_t));
  }
  Color fg = tint.a ? tint : (t.dark ? t.text_primary : t.text_secondary.mix(t.text_primary, hover_t));
  if (!enabled) fg = fg.with_alpha(0.4f);
  float inset = std::min(box.w, box.h) * (0.29f - hover_t * 0.02f + press_t * 0.02f);
  draw_icon(c, icon, box.inset(inset), fg, 2.0f);
  return r;
}

bool draw_toggle(Canvas* c, const Theme& t, const Rect& box, bool on, bool hover,
                 bool enabled, const std::string& id) {
  float h = box.h;
  Rect track(box.x, box.cy() - h * 0.5f, box.w, h);
  float on_t = animated("toggle:" + (id.empty() ? rect_key("t", box, "") : id), on, 18.0f);
  float hover_t = animated("toggle-hover:" + (id.empty() ? rect_key("t", box, "") : id),
                           hover && enabled, 18.0f);
  // Clearly visible in both states/themes: solid off track + strong border
  // (the old 14%-alpha track was nearly invisible on dark surfaces).
  Color offTrack = t.dark ? Color::rgb(0x72808F) : Color::rgb(0xC3CFC6);  // light slate: unmistakable off state on dark
  Color bg = offTrack.mix(t.accent, on_t);
  if (hover && enabled) bg = bg.lighten(t.dark ? 0.14f : 0.03f);
  if (!enabled) bg = bg.mix(t.surface_sunken, 0.45f);
  Rect draw_track = track.inset(-hover_t * 0.5f, -hover_t * 0.5f);
  c->fill_round_rect(draw_track, draw_track.h * 0.5f, bg);
  c->stroke_round_rect(draw_track.inset(0.5f), draw_track.h * 0.5f, t.dark ? 1.6f : 1.2f,
                       t.dark ? Color::rgba(0xFFFFFF, 0xA6) : Color::rgba(0x1E3A24, 0x33));
  float knobR = h * 0.5f - 3.0f;
  float knobX = lerpf(track.x + knobR + 3.0f, track.right() - knobR - 3.0f, ease::out_cubic(on_t));
  c->drop_shadow(Rect(knobX - knobR, track.cy() - knobR, knobR * 2, knobR * 2), Corners(knobR),
                 Color::rgba(0x000000, enabled ? 0x38 : 0x1C), 0.0f, 4.0f, 0.0f, 1.0f);
  c->fill_circle(knobX, track.cy(), knobR, Color(255, 255, 255));
  c->fill_ring(knobX, track.cy(), knobR - 0.5f, 1.2f, Color::rgba(0x000000, 0x40));
  return false;
}

void draw_app_icon(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box,
                   const InstalledApp& app, float radius) {
  if (auto img = app_icons::get(app)) {
    // Soft plate behind transparent icons so they read on any surface.
    c->fill_round_rect(box, radius, t.dark ? Color::rgba(0xFFFFFF, 0x24)
                                           : Color::rgba(0x1E3A24, 0x0A));
    c->draw_image(box.inset(2.0f), img->rgba.data(), img->w, img->h, radius - 2.0f);
    c->stroke_round_rect(box.inset(0.5f), radius, 1.2f, t.hairline_strong);
    return;
  }
  draw_app_tile(c, fonts, t, box, app.icon_glyph,
                uint32_t(std::hash<std::string>{}(app.name)), radius);
}

void draw_app_icon_by_id(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box,
                         const std::string& app_id, const std::string& name,
                         const std::string& glyph, float radius) {
  if (auto img = app_icons::get_by_id(app_id, "", "")) {
    c->fill_round_rect(box, radius, t.dark ? Color::rgba(0xFFFFFF, 0x24)
                                           : Color::rgba(0x1E3A24, 0x0A));
    c->draw_image(box.inset(2.0f), img->rgba.data(), img->w, img->h, radius - 2.0f);
    c->stroke_round_rect(box.inset(0.5f), radius, 1.2f, t.hairline_strong);
    return;
  }
  draw_app_tile(c, fonts, t, box, glyph, uint32_t(std::hash<std::string>{}(name)), radius);
}

int draw_segmented(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box, const std::string* labels,
                   int count, int selected, int hover_index) {
  c->fill_round_rect(box, radius::lg, t.surface_sunken);
  c->stroke_round_rect(box.inset(0.5f), radius::lg, 1.2f, t.hairline_strong);
  float segW = box.w / float(count);
  std::string key = "segmented:";
  for (int i = 0; i < count; ++i) key += labels[i] + "|";
  key += std::to_string(int(box.x));
  // Animate a continuous selection position so the pill glides between cells.
  Anim& pos = anim_registry()[key];
  pos.speed = 14.0f;
  if (!pos.initialized) {
    pos.t = float(selected);
    pos.target = float(selected);
    pos.initialized = true;
  } else {
    pos.target = float(selected);
    if (!g_anim_enabled || g_anim_dt <= 0.0f) pos.t = pos.target;
    else {
      float k = 1.0f - std::exp(-pos.speed * g_anim_dt);
      pos.t += (pos.target - pos.t) * k;
      if (std::fabs(pos.target - pos.t) < 0.001f) pos.t = pos.target;
    }
  }
  if (selected >= 0 && selected < count) {
    Rect pill(box.x + segW * pos.t + 3, box.y + 3, segW - 6, box.h - 6);
    c->drop_shadow(pill, Corners(radius::md), t.shadow, 0.0f, 6.0f, 0.0f, 1.0f);
    c->fill_round_rect(pill, radius::md,
                       t.dark ? t.accent_soft.mix(t.accent, 0.30f) : t.surface);
    c->stroke_round_rect(pill.inset(0.5f), radius::md, 1.2f,
                         t.dark ? t.accent.with_alpha(0.75f) : t.hairline);
  }
  for (int i = 0; i < count; ++i) {
    Rect cell(box.x + segW * i, box.y, segW, box.h);
    bool isSel = i == selected;
    float hover_t = animated(key + ":hover:" + std::to_string(i), i == hover_index && !isSel, 18.0f);
    if (hover_t > 0.01f)
      c->fill_round_rect(cell.inset(3), radius::md, t.surface_hover.with_alpha(0.55f * hover_t));
    Color fg = isSel ? (t.dark ? t.accent_text : t.text_primary) : t.text_secondary.mix(t.text_primary, hover_t);
    c->draw_text_centered(fonts.pick(isSel ? FontWeight::SemiBold : FontWeight::Medium), labels[i], cell, fg,
                          isSel ? FontWeight::SemiBold : FontWeight::Medium, type::label, TextAlign::Center);
  }
  return -1;
}

bool draw_search_field(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& box, const std::string& text,
                       bool focused, bool hover, bool has_query, const std::string& placeholder_text) {
  Color fill = t.dark ? t.surface_hover : t.surface_sunken;
  if (hover) fill = fill.lighten(t.dark ? 0.05f : 0.02f);
  c->fill_round_rect(box, radius::lg, fill);
  if (focused) {
    c->stroke_round_rect(box.inset(0.5f), radius::lg, 1.6f, t.accent);
  } else {
    c->stroke_round_rect(box.inset(0.5f), radius::lg, 1.2f, t.hairline_strong);
  }
  float iconSize = 15.0f;
  Rect ib(box.x + 12, box.cy() - iconSize * 0.5f, iconSize, iconSize);
  draw_icon(c, Icon::Search, ib, t.dark ? t.text_primary : (has_query ? t.text_secondary : t.text_tertiary), 2.0f);
  std::string shown = text;
  bool placeholder = shown.empty();
  if (placeholder) shown = placeholder_text;
  Color fg = placeholder ? t.text_secondary : t.text_primary;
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
  c->stroke_round_rect(box.inset(0.5f), box.h * 0.5f, 1.2f, fg.with_alpha(0.65f));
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

void draw_progress(Canvas* c, const Theme& t, const Rect& box, float p, Color fill, float rad, bool animated) {
  c->fill_round_rect(box, rad, t.dark ? Color::rgba(0xFFFFFF, 0x38) : Color::rgba(0x1E3A24, 0x12));
  p = saturate(p);
  if (p <= 0.001f) return;
  float w = std::max(box.h, box.w * p);
  c->fill_round_rect(Rect(box.x, box.y, w, box.h), rad, fill);
  if (animated && g_anim_enabled && p < 0.999f) {
    float phase = std::fmod(g_anim_clock * 0.55f, 1.4f) - 0.2f;
    float sx = box.x + w * phase;
    float sw = std::max(18.0f, w * 0.22f);
    Rect sheen(std::max(box.x, sx), box.y, std::min(sw, box.x + w - std::max(box.x, sx)), box.h);
    if (sheen.w > 0) c->fill_round_rect(sheen, rad, Color::rgba(0xFFFFFF, 0x22));
  }
}

void draw_section_label(Canvas* c, const UiFonts& fonts, const Rect& box, const std::string& text, Color color) {
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), text, box, color, FontWeight::SemiBold, type::micro,
                        TextAlign::Left);
}

void draw_tooltip(Canvas* c, const UiFonts& fonts, const Theme& t, Vec2 anchor, const std::string& text) {
  float tw = c->text_width(fonts.pick(FontWeight::Medium), text, FontWeight::Medium, type::caption);
  Rect box(anchor.x, anchor.y, tw + 20, 28);
  c->drop_shadow(box, Corners(8), Color::rgba(0x000000, 0x40), 0.0f, 10.0f, 0.0f, 3.0f);
  Color bg = t.dark ? Color::rgba(0x2C382F, 0xF5) : Color::rgba(0x16241A, 0xF2);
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
