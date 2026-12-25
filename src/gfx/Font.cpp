#include "gfx/Font.h"

#include "gfx/Canvas.h"

#include <cmath>
#include <cstring>

#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"

namespace nl {

namespace {

constexpr int kWeightCount = 4;
constexpr float kSuperSample = 3.0f; // rasterize glyphs at 3x then downscale

struct Glyph {
  int w = 0, h = 0;                  // atlas bitmap size, in raster pixels
  int bearingX = 0, bearingY = 0;    // offsets in raster pixels
  float advance = 0.0f;              // advance in raster pixels
  int atlasX = 0, atlasY = 0;
  int rasterPx = 0;
};

struct GlyphKey {
  uint32_t codepoint;
  uint32_t bucket;
  bool operator==(const GlyphKey& o) const { return codepoint == o.codepoint && bucket == o.bucket; }
};

struct GlyphKeyHash {
  size_t operator()(const GlyphKey& k) const {
    return (size_t(k.codepoint) * 2654435761u) ^ (size_t(k.bucket) * 40503u);
  }
};

struct WeightFace {
  stbtt_fontinfo info{};
  bool valid = false;
  std::vector<uint8_t> data;
};

struct Atlas {
  int width = 1024;
  int height = 1024;
  std::vector<uint8_t> pixels{std::vector<uint8_t>(size_t(1024) * 1024, 0)};
  int shelfX = 0, shelfY = 0, shelfH = 0;

  bool alloc(int w, int h, int* outX, int* outY) {
    if (w > width) return false;
    if (shelfX + w > width) {
      shelfY += shelfH + 1;
      shelfX = 0;
      shelfH = 0;
    }
    if (shelfY + h > height) {
      // Grow the atlas vertically.
      int newH = height * 2;
      std::vector<uint8_t> np(size_t(width) * size_t(newH), 0);
      for (int y = 0; y < height; ++y)
        std::memcpy(&np[size_t(y) * width], &pixels[size_t(y) * width], size_t(width));
      pixels.swap(np);
      height = newH;
    }
    shelfH = std::max(shelfH, h);
    if (shelfY + h > height) return false;
    *outX = shelfX;
    *outY = shelfY;
    shelfX += w + 1;
    return true;
  }
};

uint32_t next_cp(const std::string& s, size_t& i) {
  unsigned char c = (unsigned char)s[i];
  if (c < 0x80) { i += 1; return c; }
  if ((c >> 5) == 0x6 && i + 1 < s.size()) {
    uint32_t r = (uint32_t(c & 0x1F) << 6) | (uint32_t(s[i + 1] & 0x3F));
    i += 2; return r;
  }
  if ((c >> 4) == 0xE && i + 2 < s.size()) {
    uint32_t r = (uint32_t(c & 0x0F) << 12) | (uint32_t(s[i + 1] & 0x3F) << 6) | uint32_t(s[i + 2] & 0x3F);
    i += 3; return r;
  }
  if ((c >> 3) == 0x1E && i + 3 < s.size()) {
    uint32_t r = (uint32_t(c & 0x07) << 18) | (uint32_t(s[i + 1] & 0x3F) << 12) |
                 (uint32_t(s[i + 2] & 0x3F) << 6) | uint32_t(s[i + 3] & 0x3F);
    i += 4; return r;
  }
  i += 1;
  return c;
}

int raster_size(float size) {
  int px = int(std::lround(size * kSuperSample));
  return std::max(4, std::min(px, 400));
}

} // namespace

struct Font::Impl {
  WeightFace faces[kWeightCount];
  Atlas atlas;
  std::unordered_map<GlyphKey, Glyph, GlyphKeyHash> glyphs;

  const WeightFace* face(FontWeight w) const {
    int i = int(w);
    if (i < 0 || i >= kWeightCount) i = 0;
    if (faces[i].valid) return &faces[i];
    for (int k = 0; k < kWeightCount; ++k)
      if (faces[k].valid) return &faces[k];
    return nullptr;
  }

  const Glyph* glyph(const WeightFace* f, uint32_t cp, FontWeight w, float size) {
    int px = raster_size(size);
    GlyphKey key{cp, uint32_t(px) * 8u + uint32_t(w)};
    auto it = glyphs.find(key);
    if (it != glyphs.end()) return &it->second;

    int gi = stbtt_FindGlyphIndex(&f->info, int(cp));
    float sc = stbtt_ScaleForPixelHeight(&f->info, float(px));
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&f->info, gi, &adv, &lsb);

    Glyph g;
    g.advance = float(adv) * sc;
    g.rasterPx = px;

    if (gi != 0) {
      int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
      stbtt_GetGlyphBitmapBox(&f->info, gi, sc, sc, &x0, &y0, &x1, &y1);
      int gw = x1 - x0, gh = y1 - y0;
      if (gw > 0 && gh > 0) {
        std::vector<uint8_t> bmp(size_t(gw) * size_t(gh), 0);
        stbtt_MakeGlyphBitmap(&f->info, bmp.data(), gw, gh, gw, sc, sc, gi);
        int ax = 0, ay = 0;
        if (atlas.alloc(gw, gh, &ax, &ay)) {
          g.w = gw; g.h = gh;
          g.bearingX = x0; g.bearingY = y0;
          g.atlasX = ax; g.atlasY = ay;
          for (int row = 0; row < gh; ++row)
            std::memcpy(&atlas.pixels[size_t(ay + row) * size_t(atlas.width) + size_t(ax)],
                        &bmp[size_t(row) * size_t(gw)], size_t(gw));
        }
      }
    }
    auto res = glyphs.emplace(key, g);
    return &res.first->second;
  }
};

Font::Font() : impl_(std::make_unique<Impl>()) {}
Font::~Font() = default;

bool Font::load_weight(FontWeight w, const uint8_t* data, size_t size) {
  int idx = int(w);
  if (idx < 0 || idx >= kWeightCount) idx = 0;
  auto& face = impl_->faces[idx];
  face.data.assign(data, data + size);
  int offset = stbtt_GetFontOffsetForIndex(face.data.data(), 0);
  if (offset < 0) return false;
  if (!stbtt_InitFont(&face.info, face.data.data(), offset)) return false;
  face.valid = true;
  loaded_ = true;
  return true;
}

bool Font::load_from_memory(const uint8_t* data, size_t size) {
  return load_weight(FontWeight::Regular, data, size);
}

float Font::ascent(FontWeight w, float size) {
  const WeightFace* f = impl_->face(w);
  if (!f) return size * 0.78f;
  int a = 0, d = 0, g = 0;
  stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
  return stbtt_ScaleForPixelHeight(&f->info, size) * float(a);
}

float Font::descent(FontWeight w, float size) {
  const WeightFace* f = impl_->face(w);
  if (!f) return size * 0.22f;
  int a = 0, d = 0, g = 0;
  stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
  return stbtt_ScaleForPixelHeight(&f->info, size) * float(-d);
}

float Font::line_height(FontWeight w, float size) { return ascent(w, size) + descent(w, size); }

float Font::measure(const std::string& utf8, FontWeight w, float size) {
  const WeightFace* f = impl_->face(w);
  if (!f) return float(utf8.size()) * size * 0.55f;
  float sc = stbtt_ScaleForPixelHeight(&f->info, size);
  float total = 0.0f;
  size_t i = 0;
  while (i < utf8.size()) {
    uint32_t cp = next_cp(utf8, i);
    int gi = stbtt_FindGlyphIndex(&f->info, int(cp));
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&f->info, gi, &adv, &lsb);
    total += float(adv) * sc;
  }
  return total;
}

void Font::draw_text(Canvas* canvas, const std::string& inUtf8, float inX, float inY, Color color, FontWeight w,
                     float inSize) {
  const WeightFace* f = impl_->face(w);
  if (!f || !canvas) return;
  float scale = canvas->scale();
  float x = inX * scale;
  float y = inY * scale;
  float size = inSize * scale;
  const std::string& utf8 = inUtf8;
  Rect clip = canvas->clip();
  float penX = x;
  size_t i = 0;
  while (i < utf8.size()) {
    uint32_t cp = next_cp(utf8, i);
    const Glyph* g = impl_->glyph(f, cp, w, size);
    if (!g) break;
    float k = size / float(g->rasterPx ? g->rasterPx : 1); // raster -> requested size
    if (g->w > 0 && g->h > 0) {
      float dstW = float(g->w) * k;
      float dstH = float(g->h) * k;
      float dstX = penX + float(g->bearingX) * k;
      float dstY = y + float(g->bearingY) * k;
      Rect dst(dstX, dstY, dstW, dstH);
      Rect vis = dst.intersect(clip);
      if (!vis.empty()) {
        int y0 = std::max(0, int(std::floor(vis.y)));
        int y1 = std::min(canvas->height(), int(std::ceil(vis.bottom())));
        int x0 = std::max(0, int(std::floor(vis.x)));
        int x1 = std::min(canvas->width(), int(std::ceil(vis.right())));
        float invW = 1.0f / std::max(1.0f, dstW);
        float invH = 1.0f / std::max(1.0f, dstH);
        // Box-filter the 3x-supersampled glyph: average every atlas pixel
        // under the destination pixel. The old nearest-neighbour sample kept
        // 1 of ~9 coverage values, which is why text looked thin and dim.
        float stepX = float(g->w) * invW;
        float stepY = float(g->h) * invH;
        for (int py = y0; py < y1; ++py) {
          float v0 = (float(py) - dstY) * invH * float(g->h);
          int ay0 = clampi(int(std::floor(v0)), 0, g->h - 1);
          int ay1 = clampi(int(std::ceil(v0 + stepY)), ay0 + 1, g->h);
          for (int px = x0; px < x1; ++px) {
            float u0 = (float(px) - dstX) * invW * float(g->w);
            int ax0 = clampi(int(std::floor(u0)), 0, g->w - 1);
            int ax1 = clampi(int(std::ceil(u0 + stepX)), ax0 + 1, g->w);
            uint32_t sum = 0;
            for (int ay = ay0; ay < ay1; ++ay) {
              const uint8_t* arow = &impl_->atlas.pixels[size_t(g->atlasY + ay) * size_t(impl_->atlas.width) + g->atlasX];
              for (int ax = ax0; ax < ax1; ++ax) sum += arow[ax];
            }
            uint32_t n = uint32_t((ax1 - ax0) * (ay1 - ay0));
            uint32_t cov = n ? (sum + n / 2) / n : 0;
            if (!cov) continue;
            // Slight gamma lift: linear coverage reads thinner than intended.
            cov = std::min(255u, cov + cov / 8);
            Color cc = color;
            cc.a = uint8_t((cov * uint32_t(cc.a) + 127u) / 255u);
            canvas->plot(px, py, cc);
          }
        }
      }
    }
    penX += g->advance * k;
  }
}

} // namespace nl
