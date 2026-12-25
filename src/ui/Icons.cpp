#include "ui/Icons.h"

#include "gfx/Canvas.h"

#include <cmath>
#include <vector>

namespace nl {

namespace {

// Map a normalized [0,1] coordinate to the icon box.
struct IconScale {
  Rect box;
  float s;
  float px(float u) const { return box.x + u * box.w; }
  float py(float v) const { return box.y + v * box.h; }
  float d(float v) const { return v * std::min(box.w, box.h); }
  Vec2 pt(float u, float v) const { return Vec2(px(u), py(v)); }
};

void line(Canvas* c, const IconScale& k, float u0, float v0, float u1, float v1, Color col, float th) {
  c->draw_line(k.pt(u0, v0), k.pt(u1, v1), th, col);
}

void poly(Canvas* c, const IconScale& k, const std::vector<Vec2>& n, Color col, float th, bool closed = false) {
  std::vector<Vec2> pts;
  pts.reserve(n.size());
  for (auto& p : n) pts.push_back(k.pt(p.x, p.y));
  c->draw_polyline(pts.data(), int(pts.size()), th, col, closed);
}

// A rounded-corner polyline written in normalized coords, approximating arcs
// with a few samples.
void arc(Canvas* c, const IconScale& k, float cx, float cy, float r, float a0, float a1, Color col, float th,
         int seg = 18) {
  std::vector<Vec2> pts;
  for (int i = 0; i <= seg; ++i) {
    float t = float(i) / seg;
    float a = a0 + (a1 - a0) * t;
    pts.push_back(k.pt(cx + std::cos(a) * r, cy + std::sin(a) * r));
  }
  c->draw_polyline(pts.data(), int(pts.size()), th, col, false);
}

void dot(Canvas* c, const IconScale& k, float u, float v, float r, Color col) {
  c->fill_circle(k.px(u), k.py(v), k.d(r), col);
}

} // namespace

void draw_icon(Canvas* c, Icon icon, const Rect& box, Color color, float stroke) {
  IconScale k{box, 1.0f};
  float th = std::max(1.0f, stroke * (std::min(box.w, box.h) / 24.0f) * 1.35f);
  // Normalized stroke relative to the 24-grid.
  th = std::max(1.15f, stroke);

  switch (icon) {
    case Icon::Leaf: {
      std::vector<Vec2> p = {{0.5f, 0.86f}, {0.32f, 0.66f}, {0.24f, 0.42f}, {0.38f, 0.2f},
                             {0.62f, 0.14f}, {0.78f, 0.24f}, {0.8f, 0.46f}, {0.66f, 0.7f}};
      poly(c, k, p, color, th, true);
      line(c, k, 0.5f, 0.86f, 0.68f, 0.5f, color, th * 0.9f);
      break;
    }
    case Icon::Refresh: {
      arc(c, k, 0.5f, 0.5f, 0.3f, float(-0.55 * kPi), float(1.05 * kPi), color, th);
      // arrow head at end
      Vec2 a = k.pt(0.5f + std::cos(1.05f * kPi) * 0.3f, 0.5f + std::sin(1.05f * kPi) * 0.3f);
      line(c, k, 0.5f + std::cos(1.05f * kPi) * 0.3f, 0.5f + std::sin(1.05f * kPi) * 0.3f,
           0.5f + std::cos(1.05f * kPi) * 0.3f - 0.12f, 0.5f + std::sin(1.05f * kPi) * 0.3f - 0.02f, color, th);
      line(c, k, 0.5f + std::cos(1.05f * kPi) * 0.3f, 0.5f + std::sin(1.05f * kPi) * 0.3f,
           0.5f + std::cos(1.05f * kPi) * 0.3f + 0.02f, 0.5f + std::sin(1.05f * kPi) * 0.3f - 0.13f, color, th);
      (void)a;
      break;
    }
    case Icon::Shield: {
      poly(c, k, {{0.5f, 0.14f}, {0.8f, 0.26f}, {0.78f, 0.56f}, {0.5f, 0.86f}, {0.22f, 0.56f}, {0.2f, 0.26f}},
           color, th, true);
      poly(c, k, {{0.36f, 0.5f}, {0.46f, 0.6f}, {0.66f, 0.38f}}, color, th);
      break;
    }
    case Icon::Clock: {
      arc(c, k, 0.5f, 0.5f, 0.32f, 0, 2 * kPi, color, th, 26);
      line(c, k, 0.5f, 0.5f, 0.5f, 0.28f, color, th);
      line(c, k, 0.5f, 0.5f, 0.66f, 0.58f, color, th);
      break;
    }
    case Icon::History: {
      arc(c, k, 0.5f, 0.5f, 0.3f, float(-0.4 * kPi), float(1.6 * kPi), color, th);
      line(c, k, 0.24f, 0.42f, 0.24f, 0.2f, color, th);
      line(c, k, 0.24f, 0.42f, 0.46f, 0.42f, color, th);
      line(c, k, 0.5f, 0.34f, 0.5f, 0.52f, color, th);
      line(c, k, 0.5f, 0.52f, 0.63f, 0.6f, color, th);
      break;
    }
    case Icon::Settings: {
      // Real gear: 8 teeth + hub ring.
      for (int i = 0; i < 8; ++i) {
        float a = float(i) * kPi / 4.0f;
        line(c, k, 0.5f + std::cos(a) * 0.27f, 0.5f + std::sin(a) * 0.27f,
             0.5f + std::cos(a) * 0.40f, 0.5f + std::sin(a) * 0.40f, color, th * 1.5f);
      }
      arc(c, k, 0.5f, 0.5f, 0.27f, 0, 2 * kPi, color, th, 30);
      arc(c, k, 0.5f, 0.5f, 0.115f, 0, 2 * kPi, color, th, 22);
      break;
    }
    case Icon::Sliders: {
      line(c, k, 0.2f, 0.3f, 0.8f, 0.3f, color, th);
      line(c, k, 0.2f, 0.5f, 0.8f, 0.5f, color, th);
      line(c, k, 0.2f, 0.7f, 0.8f, 0.7f, color, th);
      dot(c, k, 0.4f, 0.3f, 0.075f, color);
      dot(c, k, 0.62f, 0.5f, 0.075f, color);
      dot(c, k, 0.36f, 0.7f, 0.075f, color);
      break;
    }
    case Icon::Download: {
      line(c, k, 0.5f, 0.16f, 0.5f, 0.6f, color, th);
      poly(c, k, {{0.32f, 0.44f}, {0.5f, 0.62f}, {0.68f, 0.44f}}, color, th);
      line(c, k, 0.24f, 0.78f, 0.76f, 0.78f, color, th);
      break;
    }
    case Icon::Check: {
      poly(c, k, {{0.24f, 0.52f}, {0.43f, 0.71f}, {0.78f, 0.3f}}, color, th);
      break;
    }
    case Icon::CheckCircle: {
      arc(c, k, 0.5f, 0.5f, 0.32f, 0, 2 * kPi, color, th, 26);
      poly(c, k, {{0.35f, 0.51f}, {0.46f, 0.62f}, {0.66f, 0.39f}}, color, th);
      break;
    }
    case Icon::X: case Icon::Close: {
      line(c, k, 0.28f, 0.28f, 0.72f, 0.72f, color, th);
      line(c, k, 0.72f, 0.28f, 0.28f, 0.72f, color, th);
      break;
    }
    case Icon::Plus: {
      line(c, k, 0.5f, 0.24f, 0.5f, 0.76f, color, th);
      line(c, k, 0.24f, 0.5f, 0.76f, 0.5f, color, th);
      break;
    }
    case Icon::Trash: {
      line(c, k, 0.22f, 0.3f, 0.78f, 0.3f, color, th);
      line(c, k, 0.4f, 0.3f, 0.42f, 0.2f, color, th);
      line(c, k, 0.6f, 0.3f, 0.58f, 0.2f, color, th);
      line(c, k, 0.42f, 0.2f, 0.58f, 0.2f, color, th);
      poly(c, k, {{0.32f, 0.3f}, {0.36f, 0.82f}, {0.64f, 0.82f}, {0.68f, 0.3f}}, color, th);
      line(c, k, 0.5f, 0.42f, 0.5f, 0.7f, color, th * 0.85f);
      break;
    }
    case Icon::Search: {
      arc(c, k, 0.44f, 0.44f, 0.24f, 0, 2 * kPi, color, th, 22);
      line(c, k, 0.62f, 0.62f, 0.8f, 0.8f, color, th);
      break;
    }
    case Icon::Sun: {
      arc(c, k, 0.5f, 0.5f, 0.18f, 0, 2 * kPi, color, th, 20);
      for (int i = 0; i < 8; ++i) {
        float a = float(i) * kPi / 4.0f;
        line(c, k, 0.5f + std::cos(a) * 0.29f, 0.5f + std::sin(a) * 0.29f,
             0.5f + std::cos(a) * 0.38f, 0.5f + std::sin(a) * 0.38f, color, th * 0.9f);
      }
      break;
    }
    case Icon::Moon: {
      arc(c, k, 0.5f, 0.5f, 0.32f, float(0.35 * kPi), float(1.65 * kPi), color, th, 22);
      arc(c, k, 0.62f, 0.42f, 0.26f, float(0.6 * kPi), float(1.4 * kPi), color, th, 14);
      break;
    }
    case Icon::Monitor: {
      Rect r(k.px(0.16f), k.py(0.24f), k.d(0.68f), k.d(0.44f));
      c->stroke_round_rect(r, 2.0f, th, color);
      line(c, k, 0.5f, 0.68f, 0.5f, 0.8f, color, th);
      line(c, k, 0.34f, 0.82f, 0.66f, 0.82f, color, th);
      break;
    }
    case Icon::Bell: case Icon::BellRing: case Icon::BellOff: {
      poly(c, k, {{0.32f, 0.66f}, {0.32f, 0.46f}, {0.36f, 0.32f}, {0.5f, 0.24f}, {0.64f, 0.32f}, {0.68f, 0.46f},
                  {0.68f, 0.66f}, {0.74f, 0.72f}, {0.26f, 0.72f}},
           color, th, true);
      arc(c, k, 0.5f, 0.76f, 0.08f, 0, kPi, color, th, 10);
      if (icon == Icon::BellRing) {
        line(c, k, 0.18f, 0.34f, 0.26f, 0.42f, color, th * 0.9f);
        line(c, k, 0.82f, 0.34f, 0.74f, 0.42f, color, th * 0.9f);
      }
      if (icon == Icon::BellOff) {
        line(c, k, 0.22f, 0.2f, 0.8f, 0.8f, color, th);
      }
      break;
    }
    case Icon::ArrowUp: {
      line(c, k, 0.5f, 0.76f, 0.5f, 0.26f, color, th);
      poly(c, k, {{0.3f, 0.44f}, {0.5f, 0.24f}, {0.7f, 0.44f}}, color, th);
      break;
    }
    case Icon::ArrowDownRight: {
      line(c, k, 0.28f, 0.28f, 0.7f, 0.7f, color, th);
      poly(c, k, {{0.38f, 0.7f}, {0.72f, 0.7f}, {0.72f, 0.36f}}, color, th);
      break;
    }
    case Icon::ChevronDown: { poly(c, k, {{0.3f, 0.42f}, {0.5f, 0.62f}, {0.7f, 0.42f}}, color, th); break; }
    case Icon::ChevronRight: { poly(c, k, {{0.42f, 0.3f}, {0.62f, 0.5f}, {0.42f, 0.7f}}, color, th); break; }
    case Icon::ChevronLeft: { poly(c, k, {{0.58f, 0.3f}, {0.38f, 0.5f}, {0.58f, 0.7f}}, color, th); break; }
    case Icon::Sparkle: case Icon::Zap: {
      poly(c, k, {{0.5f, 0.16f}, {0.6f, 0.42f}, {0.84f, 0.5f}, {0.6f, 0.58f}, {0.5f, 0.84f}, {0.4f, 0.58f},
                  {0.16f, 0.5f}, {0.4f, 0.42f}},
           color, th * 0.9f, true);
      break;
    }
    case Icon::Package: {
      poly(c, k, {{0.5f, 0.16f}, {0.82f, 0.32f}, {0.82f, 0.68f}, {0.5f, 0.84f}, {0.18f, 0.68f}, {0.18f, 0.32f}},
           color, th, true);
      line(c, k, 0.5f, 0.16f, 0.5f, 0.5f, color, th * 0.9f);
      line(c, k, 0.5f, 0.5f, 0.82f, 0.32f, color, th * 0.9f);
      line(c, k, 0.5f, 0.5f, 0.18f, 0.32f, color, th * 0.9f);
      break;
    }
    case Icon::Globe: case Icon::Wifi: {
      if (icon == Icon::Wifi) {
        arc(c, k, 0.5f, 0.72f, 0.3f, float(1.25f * kPi), float(1.75f * kPi), color, th, 12);
        arc(c, k, 0.5f, 0.72f, 0.46f, float(1.2f * kPi), float(1.8f * kPi), color, th, 14);
        dot(c, k, 0.5f, 0.76f, 0.05f, color);
      } else {
        arc(c, k, 0.5f, 0.5f, 0.32f, 0, 2 * kPi, color, th, 26);
        arc(c, k, 0.5f, 0.5f, 0.32f, float(0.5f * kPi), float(1.5f * kPi), color, th * 0.9f, 12);
        line(c, k, 0.5f, 0.18f, 0.5f, 0.82f, color, th * 0.9f);
        line(c, k, 0.2f, 0.5f, 0.8f, 0.5f, color, th * 0.9f);
      }
      break;
    }
    case Icon::Info: {
      arc(c, k, 0.5f, 0.5f, 0.32f, 0, 2 * kPi, color, th, 26);
      dot(c, k, 0.5f, 0.34f, 0.055f, color);
      line(c, k, 0.5f, 0.46f, 0.5f, 0.68f, color, th);
      break;
    }
    case Icon::Alert: {
      poly(c, k, {{0.5f, 0.16f}, {0.86f, 0.8f}, {0.14f, 0.8f}}, color, th, true);
      line(c, k, 0.5f, 0.38f, 0.5f, 0.58f, color, th);
      dot(c, k, 0.5f, 0.69f, 0.05f, color);
      break;
    }
    case Icon::Filter: {
      poly(c, k, {{0.2f, 0.26f}, {0.8f, 0.26f}, {0.58f, 0.54f}, {0.58f, 0.78f}, {0.42f, 0.7f}, {0.42f, 0.54f}},
           color, th, true);
      break;
    }
    case Icon::Sort: {
      line(c, k, 0.3f, 0.24f, 0.3f, 0.76f, color, th);
      poly(c, k, {{0.18f, 0.62f}, {0.3f, 0.78f}, {0.42f, 0.62f}}, color, th);
      line(c, k, 0.56f, 0.3f, 0.82f, 0.3f, color, th * 0.9f);
      line(c, k, 0.56f, 0.5f, 0.76f, 0.5f, color, th * 0.9f);
      line(c, k, 0.56f, 0.7f, 0.7f, 0.7f, color, th * 0.9f);
      break;
    }
    case Icon::External: {
      line(c, k, 0.5f, 0.5f, 0.8f, 0.2f, color, th);
      poly(c, k, {{0.58f, 0.2f}, {0.8f, 0.2f}, {0.8f, 0.42f}}, color, th);
      poly(c, k, {{0.68f, 0.5f}, {0.68f, 0.8f}, {0.2f, 0.8f}, {0.2f, 0.32f}, {0.5f, 0.32f}}, color, th);
      break;
    }
    case Icon::Stop: {
      Rect r(k.px(0.3f), k.py(0.3f), k.d(0.4f), k.d(0.4f));
      c->fill_round_rect(r, 2.0f, color);
      break;
    }
    case Icon::Play: {
      c->fill_polygon(std::vector<Vec2>{k.pt(0.36f, 0.26f), k.pt(0.78f, 0.5f), k.pt(0.36f, 0.74f)}.data(), 3,
                      color);
      break;
    }
    case Icon::Pause: {
      c->fill_round_rect(Rect(k.px(0.32f), k.py(0.26f), k.d(0.1f), k.d(0.48f)), 1.5f, color);
      c->fill_round_rect(Rect(k.px(0.58f), k.py(0.26f), k.d(0.1f), k.d(0.48f)), 1.5f, color);
      break;
    }
    case Icon::More: {
      dot(c, k, 0.3f, 0.5f, 0.075f, color);
      dot(c, k, 0.5f, 0.5f, 0.075f, color);
      dot(c, k, 0.7f, 0.5f, 0.075f, color);
      break;
    }
    case Icon::Star: {
      std::vector<Vec2> pts;
      for (int i = 0; i < 10; ++i) {
        float a = -kPi * 0.5f + float(i) * kPi / 5.0f;
        float r = (i % 2 == 0) ? 0.34f : 0.15f;
        pts.push_back(k.pt(0.5f + std::cos(a) * r, 0.5f + std::sin(a) * r));
      }
      poly(c, k, pts, color, th, true);
      break;
    }
    case Icon::Folder: {
      poly(c, k, {{0.2f, 0.3f}, {0.42f, 0.3f}, {0.5f, 0.4f}, {0.8f, 0.4f}, {0.8f, 0.74f}, {0.2f, 0.74f}}, color, th,
           true);
      break;
    }
    case Icon::Cpu: {
      Rect r(k.px(0.28f), k.py(0.28f), k.d(0.44f), k.d(0.44f));
      c->stroke_round_rect(r, 3.0f, th, color);
      Rect inner(k.px(0.42f), k.py(0.42f), k.d(0.16f), k.d(0.16f));
      c->stroke_round_rect(inner, 1.5f, th * 0.8f, color);
      break;
    }
    case Icon::Lock: {
      Rect r(k.px(0.28f), k.py(0.46f), k.d(0.44f), k.d(0.34f));
      c->stroke_round_rect(r, 2.5f, th, color);
      arc(c, k, 0.5f, 0.46f, 0.13f, kPi, 2 * kPi, color, th, 12);
      dot(c, k, 0.5f, 0.63f, 0.05f, color);
      break;
    }
    case Icon::Rocket: {
      poly(c, k, {{0.5f, 0.16f}, {0.66f, 0.4f}, {0.66f, 0.6f}, {0.5f, 0.8f}, {0.34f, 0.6f}, {0.34f, 0.4f}},
           color, th, true);
      dot(c, k, 0.5f, 0.44f, 0.06f, color);
      break;
    }
  }
}

void draw_logo(Canvas* c, const Rect& box, Color primary, Color secondary) {
  float s = std::min(box.w, box.h);
  Rect badge(box.cx() - s * 0.5f, box.cy() - s * 0.5f, s, s);
  float r = s * 0.30f;

  // Badge with a soft top-to-bottom gradient and a faint highlight.
  c->fill_round_rect(badge, Corners(r), Gradient{primary.lighten(0.10f), primary.darken(0.08f)});
  c->fill_round_rect(Rect(badge.x, badge.y, badge.w, badge.h * 0.5f), Corners(r, r, 0, 0),
                     Color::rgba(0xFFFFFF, 0x14));

  // Leaf: two mirrored quadratic curves from a pointed base (lower-left) to a
  // rounded tip (upper-right). Using the same control points on both sides
  // makes a clean, symmetric blade.
  float cx = badge.cx(), cy = badge.cy();
  const int N = 26;
  Vec2 base(-0.30f, 0.33f);
  Vec2 tip(0.30f, -0.33f);
  Vec2 sideA(0.26f, 0.24f);
  Vec2 sideB(-0.02f, -0.30f);
  std::vector<Vec2> leaf;
  auto toPx = [&](Vec2 v) { return Vec2(cx + v.x * s, cy + v.y * s); };
  for (int i = 0; i <= N; ++i) {
    float t = float(i) / N, u = 1.0f - t;
    leaf.push_back(toPx(Vec2(u * u * base.x + 2 * u * t * sideA.x + t * t * tip.x,
                             u * u * base.y + 2 * u * t * sideA.y + t * t * tip.y)));
  }
  for (int i = N; i >= 0; --i) {
    float t = float(i) / N, u = 1.0f - t;
    leaf.push_back(toPx(Vec2(u * u * base.x + 2 * u * t * sideB.x + t * t * tip.x,
                             u * u * base.y + 2 * u * t * sideB.y + t * t * tip.y)));
  }
  c->fill_polygon(leaf.data(), int(leaf.size()), secondary);
  // Central vein, stopping just short of each end.
  c->draw_line(toPx(Vec2(-0.235f, 0.265f)), toPx(Vec2(0.225f, -0.255f)),
               std::max(1.0f, s * 0.045f), primary.with_alpha(0.45f));
}

} // namespace nl
