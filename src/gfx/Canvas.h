// NewLeaf — a small, high quality software rasterizer.
//
// Everything in the app is drawn through this class: rounded rects, gradients,
// shadows, rings, vector icons and anti-aliased text. It targets a 32-bit
// RGBA pixel buffer that is uploaded to an SDL texture once per frame. This
// keeps the UI identical on every platform and avoids any GPU/GL dependency.
#pragma once

#include "gfx/Types.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace nl {

class Font;
struct FontAtlas;

enum class FontWeight { Regular, Medium, SemiBold, Bold };

// Horizontal text alignment for draw_text().
enum class TextAlign { Left, Center, Right };

// A vertical gradient stop pair (top -> bottom).
struct Gradient {
  Color top;
  Color bottom;
};

// Rounded-rect corner radii, clockwise from top-left.
struct Corners {
  float tl = 0, tr = 0, br = 0, bl = 0;
  Corners() = default;
  explicit Corners(float all) : tl(all), tr(all), br(all), bl(all) {}
  Corners(float tlx, float trx, float brx, float blx) : tl(tlx), tr(trx), br(brx), bl(blx) {}
};

class Canvas {
 public:
  Canvas();
  ~Canvas();
  Canvas(const Canvas&) = delete;
  Canvas& operator=(const Canvas&) = delete;

  // (Re)allocate the framebuffer. Safe to call every frame; resizes only on change.
  void resize(int width, int height);

  // UI scale (HiDPI). All incoming coordinates are in logical points and are
  // multiplied by this factor internally. Set after resize().
  void set_scale(float s) { scale_ = s > 0.05f ? s : 1.0f; }
  float scale() const { return scale_; }

  int width() const { return w_; }
  int height() const { return h_; }
  uint32_t* pixels() const { return px_; }
  Rect bounds() const { return Rect(0, 0, float(w_), float(h_)); }

  // Clear the whole surface to a solid color.
  void clear(Color c);

  // --- Clipping -----------------------------------------------------------
  void push_clip(const Rect& r);
  void pop_clip();
  void set_clip(const Rect& r) { clip_ = r.intersect(bounds()); }
  Rect clip() const { return clip_; }
  bool clip_empty() const { return clip_.empty(); }

  // --- Fills --------------------------------------------------------------
  void fill_rect(const Rect& r, Color c);
  void fill_rect(const Rect& r, const Gradient& g);
  void fill_round_rect(const Rect& r, float radius, Color c);
  void fill_round_rect(const Rect& r, const Corners& corners, Color c);
  void fill_round_rect(const Rect& r, const Corners& corners, const Gradient& g);
  // Soft vertical gradient over a rounded rect where the two colors are the
  // top/bottom stops, useful for subtle surface shading.
  void fill_circle(float cx, float cy, float radius, Color c);
  void fill_ellipse(const Rect& r, Color c);
  void fill_ring(float cx, float cy, float radius, float thickness, Color c);
  // A stroked rounded rectangle whose stroke sits on the inside edge.
  void stroke_round_rect(const Rect& r, const Corners& corners, float thickness, Color c);
  void stroke_round_rect(const Rect& r, float radius, float thickness, Color c);

  // Radial / linear accents -------------------------------------------------
  void fill_circle_gradient(float cx, float cy, float radius, Color inner, Color outer);

  // Drop shadow: a blurred, offset rounded rect. `spread` expands the shape,
  // `blur` controls softness, `dy` offsets it vertically.
  void drop_shadow(const Rect& r, const Corners& corners, Color c, float spread, float blur, float dx, float dy);

  // --- Lines & shapes -----------------------------------------------------
  void draw_line(Vec2 a, Vec2 b, float thickness, Color c);
  void draw_polyline(const Vec2* pts, int count, float thickness, Color c, bool closed = false);
  void fill_polygon(const Vec2* pts, int count, Color c);

  // --- Text ---------------------------------------------------------------
  void draw_text(Font* font, const std::string& utf8, float x, float y, Color c,
                 FontWeight weight, float size);
  // y is the baseline. x is the pen origin for Left alignment.
  float text_width(Font* font, const std::string& utf8, FontWeight weight, float size);
  float line_height(Font* font, FontWeight weight, float size);
  // Draw a single line, vertically centred inside `box`, with the given alignment.
  void draw_text_centered(Font* font, const std::string& utf8, const Rect& box, Color c,
                          FontWeight weight, float size, TextAlign align = TextAlign::Left,
                          float left_pad = 0.0f);

  // --- Utilities ----------------------------------------------------------
  // Fill a horizontal "pill" progress bar.
  void fill_progress_pill(const Rect& r, float t, Color track, Color fill);

  // Plot a single pixel with source-over blending (respects nothing, caller clips).
  void plot(int x, int y, Color c);
  // Bilinear-blit an RGBA image (row-major, 4 bytes/px) into a logical rect,
  // clipped to the current clip and rounded corners. Used for real app icons.
  void draw_image(const Rect& r, const uint8_t* rgba, int iw, int ih, float radius = 0.0f);
  int dev_width() const { return w_; }
  int dev_height() const { return h_; }

 private:
  void blend_span(int y, int x0, int x1, Color c);
  void blend_pixel(int x, int y, Color c) { plot(x, y, c); }
  void raster_round_rect(const Rect& r, const Corners& corners, const Gradient* g, Color c);
  void ensure_scratch(int n);

  // Helpers that apply the logical->device scale.
  inline Rect sx(const Rect& r) const { return Rect(r.x * scale_, r.y * scale_, r.w * scale_, r.h * scale_); }
  inline Vec2 sv(Vec2 v) const { return Vec2(v.x * scale_, v.y * scale_); }
  inline float sf(float v) const { return v * scale_; }
  inline Corners scaled(const Corners& c) const {
    return Corners(c.tl * scale_, c.tr * scale_, c.br * scale_, c.bl * scale_);
  }

  float scale_ = 1.0f;
  int w_ = 0, h_ = 0;
  int stride_ = 0;
  uint32_t* px_ = nullptr;
  Rect clip_;
  std::vector<Rect> clip_stack_;

  // Scratch buffers reused between draws to avoid per-call allocation.
  std::vector<float> mask_;
  std::vector<float> scratch_;
};

} // namespace nl
