#include "gfx/Canvas.h"

#include "gfx/Font.h"

#include <cstdlib>
#include <cstring>

namespace nl {

namespace {

inline uint32_t pack_color(Color c) {
  // RGBA8888 in memory order: r,g,b,a on little endian => 0xAABBGGRR when
  // read as a uint32. We store it directly as bytes to stay portable.
  return uint32_t(c.r) | (uint32_t(c.g) << 8) | (uint32_t(c.b) << 16) | (uint32_t(c.a) << 24);
}

// Coverage alpha (0..1) blended on top of a base color, used for AA masks.
inline Color scale_alpha(Color c, float coverage) {
  Color o = c;
  o.a = uint8_t(clampf(float(c.a) * coverage, 0.0f, 255.0f) + 0.5f);
  return o;
}

} // namespace

Canvas::Canvas() { clip_ = Rect(0, 0, 0, 0); }

Canvas::~Canvas() { std::free(px_); }

void Canvas::resize(int width, int height) {
  // A minimized/zero-size window (or a renderer reporting 0x0) must never
  // allocate a bogus buffer or crash in memset/clear.
  if (width <= 0 || height <= 0) {
    std::free(px_);
    px_ = nullptr;
    w_ = h_ = stride_ = 0;
    clip_ = Rect(0, 0, 0, 0);
    clip_stack_.clear();
    return;
  }
  if (width == w_ && height == h_ && px_) return;
  size_t bytes = size_t(width) * size_t(height) * sizeof(uint32_t);
  uint32_t* next = static_cast<uint32_t*>(std::malloc(bytes));
  if (!next) {  // out of memory: keep the old buffer rather than crashing
    return;
  }
  std::memset(next, 0, bytes);
  std::free(px_);
  px_ = next;
  w_ = width;
  h_ = height;
  stride_ = width;
  clip_ = Rect(0, 0, float(w_), float(h_));
  clip_stack_.clear();
}

void Canvas::clear(Color c) {
  if (!px_ || w_ <= 0 || h_ <= 0) return;
  uint32_t p = pack_color(c);
  size_t total = size_t(w_) * size_t(h_);
  for (size_t i = 0; i < total; ++i) px_[i] = p;
}

void Canvas::push_clip(const Rect& r) {
  clip_stack_.push_back(clip_);
  clip_ = clip_.intersect(sx(r));
}

void Canvas::pop_clip() {
  if (!clip_stack_.empty()) {
    clip_ = clip_stack_.back();
    clip_stack_.pop_back();
  } else {
    clip_ = bounds();
  }
}

void Canvas::plot(int x, int y, Color c) {
  if (c.a == 0) return;
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
  uint32_t* p = &px_[y * stride_ + x];
  if (c.a == 255) {
    *p = pack_color(c);
    return;
  }
  uint32_t dst = *p;
  int sa = c.a;
  int ia = 255 - sa;
  int dr = int(dst & 0xFF), dg = int((dst >> 8) & 0xFF), db = int((dst >> 16) & 0xFF), da = int((dst >> 24) & 0xFF);
  int r = (c.r * sa + dr * ia + 127) / 255;
  int g = (c.g * sa + dg * ia + 127) / 255;
  int b = (c.b * sa + db * ia + 127) / 255;
  int a = sa + (da * ia + 127) / 255;
  *p = uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24);
}

void Canvas::blend_span(int y, int x0, int x1, Color c) {
  if (y < 0 || y >= h_) return;
  x0 = clampi(x0, 0, w_);
  x1 = clampi(x1, 0, w_);
  for (int x = x0; x < x1; ++x) blend_pixel(x, y, c);
}

void Canvas::ensure_scratch(int n) {
  if (int(scratch_.size()) < n) scratch_.resize(n);
  if (int(mask_.size()) < n) mask_.resize(n);
}

// ---------------------------------------------------------------------------
// Rounded rectangle mask rasterization (analytic per-pixel coverage).
// ---------------------------------------------------------------------------
namespace {

// Signed distance to a rounded rect with per-corner radii.
struct RoundRectSDF {
  Rect r;
  Corners c;

  float distance(float px, float py) const {
    // Center of rect.
    float cx = r.cx(), cy = r.cy();
    float hx = r.w * 0.5f, hy = r.h * 0.5f;
    // Choose radius based on quadrant.
    float radius;
    bool rightSide = px >= cx, bottomSide = py >= cy;
    if (!rightSide && !bottomSide) radius = c.tl;
    else if (rightSide && !bottomSide) radius = c.tr;
    else if (rightSide && bottomSide) radius = c.br;
    else radius = c.bl;
    radius = clampf(radius, 0.0f, std::min(hx, hy));
    // Standard rounded-box distance.
    float qx2 = std::fabs(px - cx) - (hx - radius);
    float qy2 = std::fabs(py - cy) - (hy - radius);
    float ox = std::max(qx2, 0.0f), oy = std::max(qy2, 0.0f);
    float dist = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx2, qy2), 0.0f) - radius;
    return dist;
  }
};

} // namespace

void Canvas::raster_round_rect(const Rect& r, const Corners& corners, const Gradient* g, Color c) {
  Rect rr = r.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  RoundRectSDF sdf{r, corners};
  const float max_rad = std::max(std::max(corners.tl, corners.tr), std::max(corners.bl, corners.br));
  for (int y = y0; y < y1; ++y) {
    float fy = float(y) + 0.5f;
    Color col = c;
    if (g) {
      float tt = clampf((fy - r.y) / std::max(1.0f, r.h), 0.0f, 1.0f);
      col = g->top.mix(g->bottom, tt);
    }
    if (col.a == 0) continue;
    // Fast interior span: rows away from the top/bottom corner bands are
    // fully covered between the side insets, so fill them directly instead
    // of evaluating an SDF+sqrt per pixel. The old per-pixel path made every
    // full-screen fill (sidebar, cards, hero, transition veil) cost millions
    // of sqrt calls per frame -- the click "freeze/glitch" on low-end PCs.
    bool mid_row = fy > r.y + max_rad && fy < r.bottom() - max_rad;
    if (mid_row) {
      int ix0 = clampi(int(std::ceil(r.x)), x0, x1);
      int ix1 = clampi(int(std::floor(r.right())), x0, x1);
      if (col.a == 255) {
        uint32_t packed = pack_color(col);
        uint32_t* row = &px_[y * stride_];
        for (int x = ix0; x < ix1; ++x) row[x] = packed;
      } else {
        blend_span(y, ix0, ix1, col);
      }
      // Edge pixels still get analytic AA.
      for (int x = x0; x < ix0; ++x) {
        float cov = clampf(0.5f - sdf.distance(float(x) + 0.5f, fy), 0.0f, 1.0f);
        if (cov > 0.0f) blend_pixel(x, y, scale_alpha(col, cov));
      }
      for (int x = ix1; x < x1; ++x) {
        float cov = clampf(0.5f - sdf.distance(float(x) + 0.5f, fy), 0.0f, 1.0f);
        if (cov > 0.0f) blend_pixel(x, y, scale_alpha(col, cov));
      }
      continue;
    }
    for (int x = x0; x < x1; ++x) {
      float fx = float(x) + 0.5f;
      float d = sdf.distance(fx, fy);
      float coverage = clampf(0.5f - d, 0.0f, 1.0f);
      if (coverage <= 0.0f) continue;
      blend_pixel(x, y, scale_alpha(col, coverage));
    }
  }
}

void Canvas::draw_image(const Rect& in, const uint8_t* rgba, int iw, int ih, float radius) {
  if (!rgba || iw <= 0 || ih <= 0) return;
  Rect r = sx(in);
  float rad = radius * scale_;
  Rect rr = r.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  RoundRectSDF sdf{r, Corners(rad)};
  for (int y = y0; y < y1; ++y) {
    float v = (float(y) + 0.5f - r.y) / std::max(1.0f, r.h) * float(ih) - 0.5f;
    int sy0 = clampi(int(std::floor(v)), 0, ih - 1);
    int sy1 = std::min(ih - 1, sy0 + 1);
    float fy = clampf(v - float(sy0), 0.0f, 1.0f);
    for (int x = x0; x < x1; ++x) {
      float cov = 1.0f;
      if (rad > 0.5f) {
        cov = clampf(0.5f - sdf.distance(float(x) + 0.5f, float(y) + 0.5f), 0.0f, 1.0f);
        if (cov <= 0.0f) continue;
      }
      float u = (float(x) + 0.5f - r.x) / std::max(1.0f, r.w) * float(iw) - 0.5f;
      int sx0 = clampi(int(std::floor(u)), 0, iw - 1);
      int sx1 = std::min(iw - 1, sx0 + 1);
      float fx = clampf(u - float(sx0), 0.0f, 1.0f);
      float acc[4] = {0, 0, 0, 0};
      const int xs[2] = {sx0, sx1};
      const int ys[2] = {sy0, sy1};
      const float wx[2] = {1.0f - fx, fx};
      const float wy[2] = {1.0f - fy, fy};
      for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
          const uint8_t* px = &rgba[(size_t(ys[j]) * iw + xs[i]) * 4];
          float wgt = wx[i] * wy[j];
          // Premultiply by alpha so transparent edges don't bleed black.
          float a = float(px[3]) / 255.0f;
          acc[0] += float(px[0]) * a * wgt;
          acc[1] += float(px[1]) * a * wgt;
          acc[2] += float(px[2]) * a * wgt;
          acc[3] += float(px[3]) * wgt;
        }
      if (acc[3] < 1.0f) continue;
      float un = 255.0f / acc[3];
      Color col(uint8_t(clampf(acc[0] * un, 0, 255)), uint8_t(clampf(acc[1] * un, 0, 255)),
                uint8_t(clampf(acc[2] * un, 0, 255)), uint8_t(clampf(acc[3] * cov, 0, 255)));
      blend_pixel(x, y, col);
    }
  }
}

void Canvas::fill_rect(const Rect& r, Color c) { fill_round_rect(r, Corners(0.0f), c); }

void Canvas::fill_rect(const Rect& r, const Gradient& g) {
  raster_round_rect(sx(r), Corners(0.0f), &g, Color());
}

void Canvas::fill_round_rect(const Rect& r, float radius, Color c) {
  fill_round_rect(r, Corners(radius), c);
}

void Canvas::fill_round_rect(const Rect& r, const Corners& corners, Color c) {
  raster_round_rect(sx(r), scaled(corners), nullptr, c);
}

void Canvas::fill_round_rect(const Rect& r, const Corners& corners, const Gradient& g) {
  raster_round_rect(sx(r), scaled(corners), &g, Color());
}

void Canvas::fill_circle(float cx, float cy, float radius, Color c) {
  cx *= scale_; cy *= scale_; radius *= scale_;
  if (radius <= 0.0f) return;
  Rect bb(cx - radius, cy - radius, radius * 2, radius * 2);
  Rect rr = bb.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  for (int y = y0; y < y1; ++y) {
    float dy = float(y) + 0.5f - cy;
    for (int x = x0; x < x1; ++x) {
      float dx = float(x) + 0.5f - cx;
      float dist = std::sqrt(dx * dx + dy * dy) - radius;
      float cov = clampf(0.5f - dist, 0.0f, 1.0f);
      if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::fill_circle_gradient(float cx, float cy, float radius, Color inner, Color outer) {
  cx *= scale_; cy *= scale_; radius *= scale_;
  if (radius <= 0.0f) return;
  Rect bb(cx - radius, cy - radius, radius * 2, radius * 2);
  Rect rr = bb.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  for (int y = y0; y < y1; ++y) {
    float dy = float(y) + 0.5f - cy;
    for (int x = x0; x < x1; ++x) {
      float dx = float(x) + 0.5f - cx;
      float d = std::sqrt(dx * dx + dy * dy);
      float cov = clampf(0.5f - (d - radius), 0.0f, 1.0f);
      if (cov <= 0.0f) continue;
      float t = saturate(d / radius);
      blend_pixel(x, y, scale_alpha(inner.mix(outer, t), cov));
    }
  }
}

void Canvas::fill_ellipse(const Rect& in, Color c) {
  Rect r = sx(in);
  if (r.empty()) return;
  Rect rr = r.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  float rx = r.w * 0.5f, ry = r.h * 0.5f;
  for (int y = y0; y < y1; ++y) {
    float ny = (float(y) + 0.5f - r.cy()) / ry;
    for (int x = x0; x < x1; ++x) {
      float nx = (float(x) + 0.5f - r.cx()) / rx;
      float d = std::sqrt(nx * nx + ny * ny);
      // Convert normalized distance to an approximate pixel distance for AA.
      float pd = (d - 1.0f) * std::min(rx, ry);
      float cov = clampf(0.5f - pd, 0.0f, 1.0f);
      if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::fill_ring(float cx, float cy, float radius, float thickness, Color c) {
  cx *= scale_; cy *= scale_; radius *= scale_; thickness *= scale_;
  float outer = radius + thickness * 0.5f;
  float inner = radius - thickness * 0.5f;
  Rect bb(cx - outer, cy - outer, outer * 2, outer * 2);
  Rect rr = bb.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)), 0, w_), x1 = clampi(int(std::ceil(rr.right())), 0, w_);
  int y0 = clampi(int(std::floor(rr.y)), 0, h_), y1 = clampi(int(std::ceil(rr.bottom())), 0, h_);
  for (int y = y0; y < y1; ++y) {
    float dy = float(y) + 0.5f - cy;
    for (int x = x0; x < x1; ++x) {
      float dx = float(x) + 0.5f - cx;
      float d = std::sqrt(dx * dx + dy * dy);
      float cov_out = clampf(0.5f - (d - outer), 0.0f, 1.0f);
      float cov_in = clampf(0.5f - (inner - d), 0.0f, 1.0f);
      float cov = std::min(cov_out, cov_in);
      if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::stroke_round_rect(const Rect& in, const Corners& inCorners, float thickness, Color c) {
  Rect r = sx(in);
  Corners corners = scaled(inCorners);
  thickness *= scale_;
  Rect rr = r.intersect(clip_);
  if (rr.empty()) return;
  int x0 = clampi(int(std::floor(rr.x)) - 1, 0, w_), x1 = clampi(int(std::ceil(rr.right())) + 1, 0, w_);
  int y0 = clampi(int(std::floor(rr.y)) - 1, 0, h_), y1 = clampi(int(std::ceil(rr.bottom())) + 1, 0, h_);
  RoundRectSDF sdf{r, corners};
  float half = thickness * 0.5f;
  float band = thickness + 2.0f;
  for (int y = y0; y < y1; ++y) {
    float fy = float(y) + 0.5f;
    // Only the border band can be covered; skip the interior span entirely
    // (stroking a full-screen card used to SDF every interior pixel).
    bool mid_row = fy > r.y + band && fy < r.bottom() - band;
    int spans[2][2] = {{x0, x1}, {0, 0}};
    int nspans = 1;
    if (mid_row) {
      spans[0][1] = clampi(int(r.x + band) + 1, x0, x1);
      spans[1][0] = clampi(int(r.right() - band) - 1, x0, x1);
      spans[1][1] = x1;
      nspans = 2;
    }
    for (int s = 0; s < nspans; ++s)
      for (int x = spans[s][0]; x < spans[s][1]; ++x) {
        float fx = float(x) + 0.5f;
        float d = std::fabs(sdf.distance(fx, fy) + half) - half; // stroke centred inside
        float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
      }
  }
}

void Canvas::stroke_round_rect(const Rect& r, float radius, float thickness, Color c) {
  stroke_round_rect(r, Corners(radius), thickness, c);
}

void Canvas::drop_shadow(const Rect& in, const Corners& inCorners, Color c, float spread, float blur, float dx, float dy) {
  Rect r = sx(in);
  Corners corners = scaled(inCorners);
  spread *= scale_; blur *= scale_; dx *= scale_; dy *= scale_;
  Rect shadowRect(r.x - spread + dx, r.y - spread + dy, r.w + spread * 2, r.h + spread * 2);
  Rect expanded = shadowRect.outset(blur + 2.0f);
  Rect vis = expanded.intersect(clip_);
  if (vis.empty()) return;
  int x0 = clampi(int(std::floor(vis.x)), 0, w_), x1 = clampi(int(std::ceil(vis.right())), 0, w_);
  int y0 = clampi(int(std::floor(vis.y)), 0, h_), y1 = clampi(int(std::ceil(vis.bottom())), 0, h_);
  RoundRectSDF sdf{shadowRect, corners};
  float invBlur = 1.0f / std::max(0.5f, blur);
  for (int y = y0; y < y1; ++y) {
    float fy = float(y) + 0.5f;
    for (int x = x0; x < x1; ++x) {
      float fx = float(x) + 0.5f;
      float d = sdf.distance(fx, fy);
      if (d < -blur) continue;  // deep interior: shadow fully hidden under card
      // Smoothstep falloff outside the shape.
      float t = clampf(0.5f - d * invBlur, 0.0f, 1.0f);
      float cov = t * t * (3.0f - 2.0f * t);
      if (cov <= 0.002f) continue;
      blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::draw_line(Vec2 a, Vec2 b, float thickness, Color c) {
  Vec2 pts[2] = {a, b};
  draw_polyline(pts, 2, thickness, c, false);
}

void Canvas::draw_polyline(const Vec2* inPts, int count, float inThickness, Color c, bool closed) {
  if (count < 2) return;
  std::vector<Vec2> scaledPts(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) scaledPts[size_t(i)] = sv(inPts[i]);
  const Vec2* pts = scaledPts.data();
  float thickness = inThickness * scale_;
  float half = thickness * 0.5f;
  Rect bb(std::min(pts[0].x, pts[0].x), pts[0].y, 0, 0);
  float minx = pts[0].x, maxx = pts[0].x, miny = pts[0].y, maxy = pts[0].y;
  for (int i = 1; i < count; ++i) {
    minx = std::min(minx, pts[i].x); maxx = std::max(maxx, pts[i].x);
    miny = std::min(miny, pts[i].y); maxy = std::max(maxy, pts[i].y);
  }
  Rect vis(minx - half - 2, miny - half - 2, maxx - minx + thickness + 4, maxy - miny + thickness + 4);
  vis = vis.intersect(clip_);
  if (vis.empty()) return;
  int x0 = clampi(int(std::floor(vis.x)), 0, w_), x1 = clampi(int(std::ceil(vis.right())), 0, w_);
  int y0 = clampi(int(std::floor(vis.y)), 0, h_), y1 = clampi(int(std::ceil(vis.bottom())), 0, h_);

  int segCount = closed ? count : count - 1;
  for (int y = y0; y < y1; ++y) {
    float fy = float(y) + 0.5f;
    for (int x = x0; x < x1; ++x) {
      float fx = float(x) + 0.5f;
      float best = 1e9f;
      for (int s = 0; s < segCount; ++s) {
        Vec2 p = pts[s], q = pts[(s + 1) % count];
        float ex = q.x - p.x, ey = q.y - p.y;
        float len2 = ex * ex + ey * ey;
        float t = 0.0f;
        if (len2 > 1e-6f) t = clampf(((fx - p.x) * ex + (fy - p.y) * ey) / len2, 0.0f, 1.0f);
        float dx = fx - (p.x + ex * t), dy = fy - (p.y + ey * t);
        float d = std::sqrt(dx * dx + dy * dy);
        best = std::min(best, d);
      }
      float cov = clampf(half + 0.5f - best, 0.0f, 1.0f);
      if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::fill_polygon(const Vec2* inPts, int count, Color c) {
  if (count < 3) return;
  std::vector<Vec2> scaledPts(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) scaledPts[size_t(i)] = sv(inPts[i]);
  const Vec2* pts = scaledPts.data();
  float minx = pts[0].x, maxx = pts[0].x, miny = pts[0].y, maxy = pts[0].y;
  for (int i = 1; i < count; ++i) {
    minx = std::min(minx, pts[i].x); maxx = std::max(maxx, pts[i].x);
    miny = std::min(miny, pts[i].y); maxy = std::max(maxy, pts[i].y);
  }
  Rect vis(minx - 1, miny - 1, maxx - minx + 2, maxy - miny + 2);
  vis = vis.intersect(clip_);
  if (vis.empty()) return;
  int x0 = clampi(int(std::floor(vis.x)), 0, w_), x1 = clampi(int(std::ceil(vis.right())), 0, w_);
  int y0 = clampi(int(std::floor(vis.y)), 0, h_), y1 = clampi(int(std::ceil(vis.bottom())), 0, h_);
  // 4x vertical supersampling coverage.
  const int SS = 4;
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      int inside = 0;
      for (int sy = 0; sy < SS; ++sy) {
        float py = float(y) + (float(sy) + 0.5f) / SS;
        bool in = false;
        for (int i = 0, j = count - 1; i < count; j = i++) {
          Vec2 a = pts[i], b = pts[j];
          if (((a.y > py) != (b.y > py)) &&
              (float(x) + 0.5f < (b.x - a.x) * (py - a.y) / (b.y - a.y) + a.x))
            in = !in;
        }
        if (in) inside++;
      }
      float cov = float(inside) / SS;
      if (cov > 0.0f) blend_pixel(x, y, scale_alpha(c, cov));
    }
  }
}

void Canvas::fill_progress_pill(const Rect& r, float t, Color track, Color fill) {
  float radius = r.h * 0.5f;
  fill_round_rect(r, radius, track);
  t = saturate(t);
  if (t <= 0.0f) return;
  float w = r.w * t;
  if (w < r.h) w = r.h;
  fill_round_rect(Rect(r.x, r.y, w, r.h), radius, fill);
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------
void Canvas::draw_text(Font* font, const std::string& utf8, float x, float y, Color c, FontWeight weight, float size) {
  if (!font) return;
  font->draw_text(this, utf8, x, y, c, weight, size);
}

float Canvas::text_width(Font* font, const std::string& utf8, FontWeight weight, float size) {
  if (!font) return 0.0f;
  return font->measure(utf8, weight, size);
}

float Canvas::line_height(Font* font, FontWeight weight, float size) {
  if (!font) return size;
  return font->line_height(weight, size);
}

void Canvas::draw_text_centered(Font* font, const std::string& utf8, const Rect& box, Color c, FontWeight weight,
                                float size, TextAlign align, float left_pad) {
  if (!font) return;
  float tw = font->measure(utf8, weight, size);
  float asc = font->ascent(weight, size);
  float desc = font->descent(weight, size);
  float baseline = box.cy() + (asc + desc) * 0.5f;
  float x = box.x + left_pad;
  if (align == TextAlign::Center) x = box.cx() - tw * 0.5f;
  else if (align == TextAlign::Right) x = box.right() - tw - left_pad;
  // Snap to whole pixels for crisper stems.
  x = std::round(x);
  baseline = std::round(baseline);
  font->draw_text(this, utf8, x, baseline, c, weight, size);
}

} // namespace nl
