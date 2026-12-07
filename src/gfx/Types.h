// NewLeaf — basic geometry, color and easing helpers shared by the UI and renderer.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace nl {

constexpr float kPi = 3.14159265358979323846f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline int   clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }

// ---------------------------------------------------------------------------
// Easing
// ---------------------------------------------------------------------------
namespace ease {
inline float linear(float t) { return t; }
inline float out_cubic(float t) { float u = 1.0f - t; return 1.0f - u * u * u; }
inline float in_out_cubic(float t) {
  return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}
inline float out_quart(float t) { float u = 1.0f - t; return 1.0f - u * u * u * u; }
inline float out_back(float t) {
  const float c1 = 1.70158f, c3 = c1 + 1.0f, u = t - 1.0f;
  return 1.0f + c3 * u * u * u + c1 * u * u;
}
inline float out_expo(float t) { return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t); }
} // namespace ease

// ---------------------------------------------------------------------------
// Color — straight (non-premultiplied) sRGB, 8 bits per channel.
// ---------------------------------------------------------------------------
struct Color {
  uint8_t r = 0, g = 0, b = 0, a = 255;

  constexpr Color() = default;
  constexpr Color(uint8_t rr, uint8_t gg, uint8_t bb, uint8_t aa = 255)
      : r(rr), g(gg), b(bb), a(aa) {}

  static constexpr Color rgb(uint32_t hex) {
    return Color(uint8_t((hex >> 16) & 0xFF), uint8_t((hex >> 8) & 0xFF), uint8_t(hex & 0xFF), 255);
  }
  static constexpr Color rgba(uint32_t hex, uint8_t alpha) {
    return Color(uint8_t((hex >> 16) & 0xFF), uint8_t((hex >> 8) & 0xFF), uint8_t(hex & 0xFF), alpha);
  }
  static Color white(float alpha = 1.0f) { return Color(255, 255, 255, uint8_t(saturate(alpha) * 255.0f + 0.5f)); }
  static Color black(float alpha = 1.0f) { return Color(0, 0, 0, uint8_t(saturate(alpha) * 255.0f + 0.5f)); }

  Color with_alpha(float alpha) const {
    Color c = *this;
    c.a = uint8_t(saturate(alpha) * 255.0f + 0.5f);
    return c;
  }
  float alpha_f() const { return a / 255.0f; }

  Color mix(const Color& o, float t) const {
    t = saturate(t);
    auto m = [t](uint8_t x, uint8_t y) { return uint8_t(float(x) + (float(y) - float(x)) * t + 0.5f); };
    return Color(m(r, o.r), m(g, o.g), m(b, o.b), m(a, o.a));
  }
  Color lighten(float amount) const { return mix(Color(255, 255, 255, a), amount); }
  Color darken(float amount) const { return mix(Color(0, 0, 0, a), amount); }

  // Relative luminance (sRGB weights) as a fast approximation.
  float luminance() const { return (0.2126f * r + 0.7152f * g + 0.0722f * b) / 255.0f; }

  bool operator==(const Color& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
  bool operator!=(const Color& o) const { return !(*this == o); }
};

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
struct Vec2 {
  float x = 0, y = 0;
  Vec2() = default;
  Vec2(float xx, float yy) : x(xx), y(yy) {}
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  Rect() = default;
  Rect(float xx, float yy, float ww, float hh) : x(xx), y(yy), w(ww), h(hh) {}

  float right() const { return x + w; }
  float bottom() const { return y + h; }
  float cx() const { return x + w * 0.5f; }
  float cy() const { return y + h * 0.5f; }

  bool contains(float px, float py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
  }
  bool contains(const Vec2& p) const { return contains(p.x, p.y); }

  bool empty() const { return w <= 0.0f || h <= 0.0f; }
  Rect inset(float d) const { return Rect(x + d, y + d, w - 2 * d, h - 2 * d); }
  Rect inset(float dx, float dy) const { return Rect(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
  Rect outset(float d) const { return Rect(x - d, y - d, w + 2 * d, h + 2 * d); }
  Rect offset(float dx, float dy) const { return Rect(x + dx, y + dy, w, h); }
  Rect intersect(const Rect& o) const {
    float nx = std::max(x, o.x), ny = std::max(y, o.y);
    float r = std::min(right(), o.right()), b = std::min(bottom(), o.bottom());
    return Rect(nx, ny, std::max(0.0f, r - nx), std::max(0.0f, b - ny));
  }
  Rect clip_to(const Rect& other) const { return intersect(other); }
};

} // namespace nl
