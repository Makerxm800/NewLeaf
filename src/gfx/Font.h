// NewLeaf — text rendering.
//
// Glyphs are rasterized once per (weight, pixel size, DPI scale) into an
// anti-aliased alpha atlas using stb_truetype, then blitted as coverage masks.
// A small RGB subpixel offset is applied for sub-pixel horizontal positioning,
// which keeps text smooth without needing SDFs or shaders.
#pragma once

#include "gfx/Types.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace nl {

class Canvas;
enum class FontWeight;

class Font {
 public:
  Font();
  ~Font();
  Font(const Font&) = delete;
  Font& operator=(const Font&) = delete;

  // Load a TTF from memory (data must outlive the Font).
  bool load_from_memory(const uint8_t* data, size_t size);
  bool loaded() const { return loaded_; }

  // Register a font file for a given weight.
  bool load_weight(FontWeight w, const uint8_t* data, size_t size);

  float measure(const std::string& utf8, FontWeight w, float size);
  float ascent(FontWeight w, float size);
  float descent(FontWeight w, float size);
  float line_height(FontWeight w, float size);

  void draw_text(Canvas* canvas, const std::string& utf8, float x, float y, Color color, FontWeight w, float size);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool loaded_ = false;
};

} // namespace nl
